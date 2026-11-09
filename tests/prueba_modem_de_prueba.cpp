#include <array>
#include <chrono>
#include <cstdint>
#include <string>

#include "modem_de_prueba.h"
#include <doctest/doctest.h>
#include <miniupnpc.h>
#include <upnpcommands.h>
#include <upnperrors.h>

using namespace std::chrono_literals;

namespace {

constexpr const char* kServicio = "urn:schemas-upnp-org:service:WANIPConnection:1";

class Enchufe {
 public:
  explicit Enchufe(int tipo) : valor_(socket(AF_INET, tipo, 0)) {}
  ~Enchufe() {
    if (valor_ != INVALID_SOCKET) {
      closesocket(valor_);
    }
  }
  Enchufe(const Enchufe&) = delete;
  Enchufe& operator=(const Enchufe&) = delete;

  SOCKET get() const { return valor_; }

 private:
  SOCKET valor_;
};

sockaddr_in local(std::uint16_t puerto) {
  sockaddr_in direccion{};
  direccion.sin_family = AF_INET;
  direccion.sin_addr.s_addr = htonl(0x7F000001);
  direccion.sin_port = htons(puerto);
  return direccion;
}

void conectar(const Enchufe& tcp, std::uint16_t puerto) {
  REQUIRE(tcp.get() != INVALID_SOCKET);
  const sockaddr_in destino = local(puerto);
  REQUIRE(connect(tcp.get(), reinterpret_cast<const sockaddr*>(&destino), static_cast<int>(sizeof(destino))) == 0);
  const DWORD limite = 5000;
  REQUIRE(setsockopt(tcp.get(), SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&limite),
                     static_cast<int>(sizeof(limite))) == 0);
}

std::string conversar(std::uint16_t puerto, const std::string& pedido) {
  const Enchufe tcp(SOCK_STREAM);
  conectar(tcp, puerto);
  std::size_t enviado = 0;
  while (enviado < pedido.size()) {
    const int enviados =
        send(tcp.get(), pedido.data() + enviado, static_cast<int>(pedido.size() - enviado), 0);
    if (enviados <= 0) {
      break;
    }
    enviado += static_cast<std::size_t>(enviados);
  }
  std::string respuesta;
  std::array<char, 4096> trozo{};
  for (;;) {
    const int leidos = recv(tcp.get(), trozo.data(), static_cast<int>(trozo.size()), 0);
    if (leidos <= 0) {
      return respuesta;
    }
    respuesta.append(trozo.data(), static_cast<std::size_t>(leidos));
  }
}

bool mandar_datagrama(const Enchufe& udp, std::uint16_t puerto, const std::string& datos) {
  const sockaddr_in destino = local(puerto);
  return sendto(udp.get(), datos.data(), static_cast<int>(datos.size()), 0,
                reinterpret_cast<const sockaddr*>(&destino),
                static_cast<int>(sizeof(destino))) == static_cast<int>(datos.size());
}

std::string buscar(std::uint16_t puerto, const std::string& st, std::chrono::milliseconds espera = 2s) {
  const Enchufe udp(SOCK_DGRAM);
  REQUIRE(udp.get() != INVALID_SOCKET);
  REQUIRE(mandar_datagrama(udp, puerto,
                           "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nST: " + st +
                               "\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\n\r\n"));
  fd_set lectura;
  FD_ZERO(&lectura);
  FD_SET(udp.get(), &lectura);
  timeval limite{static_cast<long>(espera.count() / 1000), static_cast<long>(espera.count() % 1000 * 1000)};
  if (select(0, &lectura, nullptr, nullptr, &limite) != 1) {
    return std::string();
  }
  std::array<char, 2048> respuesta{};
  const int leidos = recv(udp.get(), respuesta.data(), static_cast<int>(respuesta.size()), 0);
  return leidos > 0 ? std::string(respuesta.data(), static_cast<std::size_t>(leidos)) : std::string();
}

bool empieza_con(const std::string& texto, const std::string& inicio) { return texto.rfind(inicio, 0) == 0; }

class Router {
 public:
  explicit Router(const std::string& url) {
    encontrado_ = UPNP_GetIGDFromUrl(url.c_str(), &urls_, &datos_, ip_local_.data(),
                                     static_cast<int>(ip_local_.size())) == 1;
  }
  ~Router() { FreeUPNPUrls(&urls_); }
  Router(const Router&) = delete;
  Router& operator=(const Router&) = delete;

  bool encontrado() const { return encontrado_; }
  const UPNPUrls& urls() const { return urls_; }
  const IGDdatas& datos() const { return datos_; }
  std::string ip_local() const { return ip_local_.data(); }
  const char* control() const { return urls_.controlURL; }
  const char* servicio() const { return datos_.first.servicetype; }

  int abrir(const char* puerto, const char* cliente, const char* protocolo, const char* descripcion = "Ventrik",
            const char* duracion = "0") const {
    return UPNP_AddPortMapping(control(), servicio(), puerto, puerto, cliente, descripcion, protocolo, nullptr,
                               duracion);
  }

  int borrar(const char* puerto, const char* protocolo) const {
    return UPNP_DeletePortMapping(control(), servicio(), puerto, protocolo, nullptr);
  }

 private:
  UPNPUrls urls_{};
  IGDdatas datos_{};
  std::array<char, 64> ip_local_{};
  bool encontrado_ = false;
};

struct Entrada {
  std::array<char, 6> externo{};
  std::array<char, 4> protocolo{};
  std::array<char, 16> cliente{};
  std::array<char, 6> interno{};
  std::array<char, 80> descripcion{};
  std::array<char, 4> activo{};
  std::array<char, 64> remoto{};
  std::array<char, 16> duracion{};
};

int consultar(const Router& router, const char* puerto, const char* protocolo, Entrada& entrada) {
  return UPNP_GetSpecificPortMappingEntry(router.control(), router.servicio(), puerto, protocolo, nullptr,
                                          entrada.cliente.data(), entrada.interno.data(),
                                          entrada.descripcion.data(), entrada.activo.data(),
                                          entrada.duracion.data());
}

int listar(const Router& router, const char* indice, Entrada& entrada) {
  return UPNP_GetGenericPortMappingEntry(router.control(), router.servicio(), indice, entrada.externo.data(),
                                         entrada.cliente.data(), entrada.interno.data(),
                                         entrada.protocolo.data(), entrada.descripcion.data(),
                                         entrada.activo.data(), entrada.remoto.data(), entrada.duracion.data());
}

}

TEST_CASE("módem de prueba: miniupnpc lee la descripción y la IP externa") {
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  CHECK(modem.puerto_ssdp() != 0);
  CHECK(modem.puerto_http() != 0);
  const Router router(modem.url_de_descripcion());
  REQUIRE(router.encontrado());
  CHECK(std::string(router.urls().rootdescURL) == modem.url_de_descripcion());
  CHECK(std::string(router.control()) == modem.url_de_control());
  CHECK(std::string(router.servicio()) == kServicio);
  CHECK(std::string(router.datos().CIF.servicetype) ==
        "urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1");
  CHECK(router.ip_local() == "127.0.0.1");
  std::array<char, 16> ip{};
  CHECK(UPNP_GetExternalIPAddress(router.control(), router.servicio(), ip.data()) == UPNPCOMMAND_SUCCESS);
  CHECK(std::string(ip.data()) == "203.0.113.7");
  std::array<char, 64> estado{};
  std::array<char, 64> ultimo_error{};
  unsigned int encendido = 0;
  CHECK(UPNP_GetStatusInfo(router.control(), router.servicio(), estado.data(), &encendido, ultimo_error.data()) ==
        UPNPCOMMAND_SUCCESS);
  CHECK(std::string(estado.data()) == "Connected");
}

TEST_CASE("módem de prueba: la IP externa la elige la prueba") {
  prueba::ModemDePrueba modem(0, "198.51.100.20");
  REQUIRE(modem.ok());
  CHECK(modem.ip_externa() == "198.51.100.20");
  const Router router(modem.url_de_descripcion());
  REQUIRE(router.encontrado());
  std::array<char, 16> ip{};
  CHECK(UPNP_GetExternalIPAddress(router.control(), router.servicio(), ip.data()) == UPNPCOMMAND_SUCCESS);
  CHECK(std::string(ip.data()) == "198.51.100.20");
}

TEST_CASE("módem de prueba: abre, consulta, lista y borra un reenvío") {
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  const Router router(modem.url_de_descripcion());
  REQUIRE(router.encontrado());

  CHECK(router.abrir("7700", "192.168.1.50", "UDP", "Ventrik", "3600") == UPNPCOMMAND_SUCCESS);
  REQUIRE(modem.cantidad_de_reenvios() == 1);
  const auto guardado = modem.reenvio(7700, "UDP");
  REQUIRE(guardado);
  CHECK(guardado->cliente == "192.168.1.50");
  CHECK(guardado->puerto_interno == 7700);
  CHECK(guardado->descripcion == "Ventrik");
  CHECK(guardado->duracion == 3600);
  CHECK_FALSE(modem.reenvio(7700, "TCP"));

  Entrada entrada;
  CHECK(consultar(router, "7700", "UDP", entrada) == UPNPCOMMAND_SUCCESS);
  CHECK(std::string(entrada.cliente.data()) == "192.168.1.50");
  CHECK(std::string(entrada.interno.data()) == "7700");
  CHECK(std::string(entrada.descripcion.data()) == "Ventrik");
  CHECK(std::string(entrada.activo.data()) == "1");
  CHECK(std::string(entrada.duracion.data()) == "3600");
  Entrada ausente;
  CHECK(consultar(router, "7701", "UDP", ausente) == 714);
  CHECK(consultar(router, "7700", "TCP", ausente) == 714);

  Entrada primera;
  CHECK(listar(router, "0", primera) == UPNPCOMMAND_SUCCESS);
  CHECK(std::string(primera.externo.data()) == "7700");
  CHECK(std::string(primera.protocolo.data()) == "UDP");
  CHECK(std::string(primera.cliente.data()) == "192.168.1.50");
  CHECK(std::string(primera.interno.data()) == "7700");
  CHECK(std::string(primera.descripcion.data()) == "Ventrik");
  CHECK(std::string(primera.duracion.data()) == "3600");
  Entrada fuera;
  CHECK(listar(router, "1", fuera) == 713);
  CHECK(std::string(strupnperror(713)) == "SpecifiedArrayIndexInvalid");

  CHECK(router.borrar("7700", "UDP") == UPNPCOMMAND_SUCCESS);
  CHECK(modem.cantidad_de_reenvios() == 0);
  CHECK(router.borrar("7700", "UDP") == 714);
  CHECK(listar(router, "0", fuera) == 713);
}

TEST_CASE("módem de prueba: un puerto que ya va a otro equipo no se puede tomar") {
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  modem.ocupar(7700, "UDP", "192.168.1.99");
  const Router router(modem.url_de_descripcion());
  REQUIRE(router.encontrado());

  const int resultado = router.abrir("7700", "192.168.1.50", "UDP");
  CHECK(resultado == 718);
  CHECK(std::string(strupnperror(resultado)) == "ConflictInMappingEntry");
  REQUIRE(modem.reenvio(7700, "UDP"));
  CHECK(modem.reenvio(7700, "UDP")->cliente == "192.168.1.99");

  CHECK(router.abrir("7700", "192.168.1.50", "TCP") == UPNPCOMMAND_SUCCESS);
  CHECK(router.abrir("7700", "192.168.1.99", "UDP", "renovado", "60") == UPNPCOMMAND_SUCCESS);
  CHECK(modem.cantidad_de_reenvios() == 2);
  REQUIRE(modem.reenvio(7700, "UDP"));
  CHECK(modem.reenvio(7700, "UDP")->descripcion == "renovado");
}

TEST_CASE("módem de prueba: contesta M-SEARCH solo cuando buscan un router") {
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  for (const char* st : {"ssdp:all", "upnp:rootdevice", "urn:schemas-upnp-org:device:InternetGatewayDevice:1"}) {
    CAPTURE(st);
    const std::string respuesta = buscar(modem.puerto_ssdp(), st);
    CHECK(empieza_con(respuesta, "HTTP/1.1 200 OK\r\n"));
    CHECK(respuesta.find("\r\nLOCATION: " + modem.url_de_descripcion() + "\r\n") != std::string::npos);
    CHECK(respuesta.find("\r\nUSN: uuid:") != std::string::npos);
    CHECK(respuesta.find("\r\nST: ") != std::string::npos);
  }
  CHECK(buscar(modem.puerto_ssdp(), "upnp:rootdevice").find("\r\nST: upnp:rootdevice\r\n") != std::string::npos);
  CHECK(buscar(modem.puerto_ssdp(), "urn:schemas-upnp-org:device:MediaServer:1", 300ms).empty());
  CHECK(buscar(modem.puerto_ssdp(), "urn:schemas-upnp-org:device:InternetGatewayDevice:2", 300ms).empty());
}

TEST_CASE("módem de prueba: escucha SSDP en el puerto que pide la prueba y lo suelta al cerrarse") {
  std::uint16_t libre = 0;
  {
    const Enchufe tanteo(SOCK_DGRAM);
    REQUIRE(tanteo.get() != INVALID_SOCKET);
    sockaddr_in direccion = local(0);
    int largo = static_cast<int>(sizeof(direccion));
    REQUIRE(bind(tanteo.get(), reinterpret_cast<const sockaddr*>(&direccion), largo) == 0);
    REQUIRE(getsockname(tanteo.get(), reinterpret_cast<sockaddr*>(&direccion), &largo) == 0);
    libre = ntohs(direccion.sin_port);
  }
  REQUIRE(libre != 0);
  {
    prueba::ModemDePrueba modem(libre);
    REQUIRE(modem.ok());
    CHECK(modem.puerto_ssdp() == libre);
    CHECK(!buscar(libre, "upnp:rootdevice").empty());
  }
  prueba::ModemDePrueba otro(libre);
  CHECK(otro.ok());
}

TEST_CASE("módem de prueba: la basura no lo traba") {
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  const Enchufe mudo(SOCK_STREAM);
  conectar(mudo, modem.puerto_http());

  const std::uint16_t http = modem.puerto_http();
  CHECK(empieza_con(conversar(http, std::string(70000, 'x')), "HTTP/1.1 413 "));
  CHECK(empieza_con(conversar(http, "basura\r\n\r\n"), "HTTP/1.1 400 "));
  CHECK(empieza_con(conversar(http, "POST /ctl/IPConn HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n"),
                    "HTTP/1.1 413 "));
  CHECK(empieza_con(conversar(http, "POST /ctl/IPConn HTTP/1.1\r\nContent-Length: -1\r\n\r\n"), "HTTP/1.1 400 "));
  CHECK(empieza_con(
      conversar(http, "POST /ctl/IPConn HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 1\r\n\r\nx"),
      "HTTP/1.1 400 "));
  CHECK(empieza_con(conversar(http, "POST /ctl/IPConn HTTP/1.1\r\n\r\n"), "HTTP/1.1 411 "));
  CHECK(empieza_con(conversar(http, "GET /otra HTTP/1.1\r\n\r\n"), "HTTP/1.1 404 "));
  const std::string accion_rara = conversar(
      http, "POST /ctl/IPConn HTTP/1.1\r\nSOAPAction: \"" + std::string(kServicio) +
                "#Romper\"\r\nContent-Length: 0\r\n\r\n");
  CHECK(empieza_con(accion_rara, "HTTP/1.1 500 "));
  CHECK(accion_rara.find("<errorCode>401</errorCode>") != std::string::npos);

  {
    const Enchufe udp(SOCK_DGRAM);
    REQUIRE(udp.get() != INVALID_SOCKET);
    CHECK(mandar_datagrama(udp, modem.puerto_ssdp(), "basura"));
    CHECK(mandar_datagrama(udp, modem.puerto_ssdp(), std::string(65000, 'x')));
    CHECK(mandar_datagrama(udp, modem.puerto_ssdp(), "M-SEARCH * HTTP/1.1\r\nST: ssdp:all\r\n\r\n"));
  }
  CHECK(!buscar(modem.puerto_ssdp(), "ssdp:all").empty());

  const Router router(modem.url_de_descripcion());
  REQUIRE(router.encontrado());
  std::array<char, 16> ip{};
  CHECK(UPNP_GetExternalIPAddress(router.control(), router.servicio(), ip.data()) == UPNPCOMMAND_SUCCESS);
  CHECK(router.abrir("7700", "no-es-una-ip", "UDP") == 402);
  CHECK(router.abrir("7700", "192.168.1.50", "XYZ") == 402);
  CHECK(router.abrir("7700", "192.168.1.50", "UDP", "Ventrik", "mucho") == 402);
  CHECK(router.abrir("0", "192.168.1.50", "UDP") == 716);
  CHECK(modem.cantidad_de_reenvios() == 0);

  std::array<char, 16> sobrante{};
  CHECK(recv(mudo.get(), sobrante.data(), static_cast<int>(sobrante.size()), 0) == 0);
}

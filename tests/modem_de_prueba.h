#pragma once

#include <winsock2.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace prueba {

struct Reenvio {
  std::string cliente;
  std::uint16_t puerto_interno = 0;
  std::string descripcion;
  std::uint32_t duracion = 0;
};

class ModemDePrueba {
 public:
  explicit ModemDePrueba(std::uint16_t puerto_pedido = 0, std::string ip = "203.0.113.7")
      : ip_externa_(std::move(ip)) {
    udp_ = Enchufe(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    escucha_ = Enchufe(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    u_long sin_trabarse = 1;
    if (!udp_.valido() || !escucha_.valido() || !enlazar(udp_, puerto_pedido, puerto_ssdp_) ||
        !enlazar(escucha_, 0, puerto_http_) || listen(escucha_.get(), SOMAXCONN) != 0 ||
        ioctlsocket(udp_.get(), FIONBIO, &sin_trabarse) != 0 ||
        ioctlsocket(escucha_.get(), FIONBIO, &sin_trabarse) != 0) {
      return;
    }
    ok_ = true;
    hilo_ = std::thread([this] { atender(); });
  }

  ~ModemDePrueba() {
    seguir_ = false;
    if (hilo_.joinable()) {
      hilo_.join();
    }
  }

  ModemDePrueba(const ModemDePrueba&) = delete;
  ModemDePrueba& operator=(const ModemDePrueba&) = delete;

  bool ok() const { return ok_; }
  std::uint16_t puerto_ssdp() const { return puerto_ssdp_; }
  std::uint16_t puerto_http() const { return puerto_http_; }
  const std::string& ip_externa() const { return ip_externa_; }

  std::string url_de_descripcion() const {
    return "http://127.0.0.1:" + std::to_string(puerto_http_) + kRutaDescripcion;
  }

  std::string url_de_control() const {
    return "http://127.0.0.1:" + std::to_string(puerto_http_) + kRutaControl;
  }

  void ocupar(std::uint16_t puerto, const std::string& protocolo, const std::string& otro_cliente) {
    const std::lock_guard<std::mutex> cerrojo(mutex_);
    reenvios_[Clave(puerto, protocolo)] = Reenvio{otro_cliente, puerto, "otro equipo", 0};
  }

  std::size_t cantidad_de_reenvios() const {
    const std::lock_guard<std::mutex> cerrojo(mutex_);
    return reenvios_.size();
  }

  void solo_permanentes(bool valor) { solo_permanentes_ = valor; }
  void sin_fin(bool valor) { sin_fin_ = valor; }
  void fallar_agregar_udp(int codigo) { falla_udp_ = codigo; }
  void fallar_consulta(int codigo) { falla_consulta_ = codigo; }
  std::size_t cantidad_de_soap() const { return soap_; }

  void control_en(const std::string& host) {
    const std::lock_guard<std::mutex> cerrojo(mutex_);
    host_de_control_ = host;
  }

  std::optional<Reenvio> reenvio(std::uint16_t puerto, const std::string& protocolo) const {
    const std::lock_guard<std::mutex> cerrojo(mutex_);
    const auto encontrado = reenvios_.find(Clave(puerto, protocolo));
    if (encontrado == reenvios_.end()) {
      return std::nullopt;
    }
    return encontrado->second;
  }

 private:
  using Clave = std::pair<std::uint16_t, std::string>;

  static constexpr std::uint32_t kLocal = 0x7F000001;
  static constexpr std::size_t kTope = 64 * 1024;
  static constexpr std::size_t kConexionesMaximas = 16;
  static constexpr std::chrono::milliseconds kLimitePorConexion{2000};
  static constexpr const char* kRutaDescripcion = "/descripcion.xml";
  static constexpr const char* kRutaControl = "/ctl/IPConn";
  static constexpr const char* kServicio = "urn:schemas-upnp-org:service:WANIPConnection:1";
  static constexpr const char* kRouter = "urn:schemas-upnp-org:device:InternetGatewayDevice:1";
  static constexpr const char* kUuid = "uuid:5e1a0c3a-7e57-4d0d-9e6a-0000000000a1";

  class Enchufe {
   public:
    Enchufe() = default;
    explicit Enchufe(SOCKET valor) : valor_(valor) {}
    Enchufe(Enchufe&& otro) noexcept : valor_(std::exchange(otro.valor_, INVALID_SOCKET)) {}
    Enchufe& operator=(Enchufe&& otro) noexcept {
      if (this != &otro) {
        cerrar();
        valor_ = std::exchange(otro.valor_, INVALID_SOCKET);
      }
      return *this;
    }
    Enchufe(const Enchufe&) = delete;
    Enchufe& operator=(const Enchufe&) = delete;
    ~Enchufe() { cerrar(); }

    SOCKET get() const { return valor_; }
    bool valido() const { return valor_ != INVALID_SOCKET; }
    void cerrar() {
      if (valido()) {
        closesocket(valor_);
        valor_ = INVALID_SOCKET;
      }
    }

   private:
    SOCKET valor_ = INVALID_SOCKET;
  };

  enum class Estado { leyendo, respondiendo, cerrando };

  struct Conexion {
    Enchufe enchufe;
    Estado estado = Estado::leyendo;
    std::string entrada;
    std::string salida;
    std::size_t enviado = 0;
    std::chrono::steady_clock::time_point hasta;
    bool sin_fin = false;
  };

  static bool enlazar(const Enchufe& enchufe, std::uint16_t pedido, std::uint16_t& elegido) {
    sockaddr_in direccion{};
    direccion.sin_family = AF_INET;
    direccion.sin_addr.s_addr = htonl(kLocal);
    direccion.sin_port = htons(pedido);
    int largo = static_cast<int>(sizeof(direccion));
    if (bind(enchufe.get(), reinterpret_cast<const sockaddr*>(&direccion), largo) != 0 ||
        getsockname(enchufe.get(), reinterpret_cast<sockaddr*>(&direccion), &largo) != 0) {
      return false;
    }
    elegido = ntohs(direccion.sin_port);
    return true;
  }

  static char minuscula(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

  static bool iguales(std::string_view a, std::string_view b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](char x, char y) { return minuscula(x) == minuscula(y); });
  }

  static std::string_view recortar(std::string_view texto) {
    while (!texto.empty() && (texto.front() == ' ' || texto.front() == '\t')) {
      texto.remove_prefix(1);
    }
    while (!texto.empty() && (texto.back() == ' ' || texto.back() == '\t')) {
      texto.remove_suffix(1);
    }
    return texto;
  }

  static std::vector<std::string_view> cabeceras(std::string_view bloque, std::string_view nombre) {
    std::vector<std::string_view> encontradas;
    std::size_t inicio = bloque.find("\r\n");
    while (inicio != std::string_view::npos) {
      inicio += 2;
      const std::size_t fin = bloque.find("\r\n", inicio);
      const std::string_view linea =
          bloque.substr(inicio, fin == std::string_view::npos ? std::string_view::npos : fin - inicio);
      const std::size_t dos_puntos = linea.find(':');
      if (dos_puntos != std::string_view::npos && iguales(recortar(linea.substr(0, dos_puntos)), nombre)) {
        encontradas.push_back(recortar(linea.substr(dos_puntos + 1)));
      }
      inicio = fin;
    }
    return encontradas;
  }

  static std::optional<std::uint32_t> numero(std::string_view texto, std::uint32_t maximo) {
    if (texto.empty() || texto.size() > 10) {
      return std::nullopt;
    }
    std::uint64_t valor = 0;
    for (const char c : texto) {
      if (c < '0' || c > '9') {
        return std::nullopt;
      }
      valor = valor * 10 + static_cast<std::uint64_t>(c - '0');
    }
    if (valor > maximo) {
      return std::nullopt;
    }
    return static_cast<std::uint32_t>(valor);
  }

  static bool es_ipv4(std::string_view texto) {
    for (int parte = 0; parte < 4; ++parte) {
      const std::size_t punto = parte < 3 ? texto.find('.') : texto.size();
      if (punto == std::string_view::npos || punto > 3 || !numero(texto.substr(0, punto), 255)) {
        return false;
      }
      texto.remove_prefix(parte < 3 ? punto + 1 : punto);
    }
    return texto.empty();
  }

  static std::optional<std::string_view> valor_de(std::string_view cuerpo, const std::string& nombre) {
    const std::string abre = "<" + nombre;
    const std::string cierra = "</" + nombre + ">";
    for (std::size_t inicio = cuerpo.find(abre); inicio != std::string_view::npos;
         inicio = cuerpo.find(abre, inicio + 1)) {
      const std::size_t despues = inicio + abre.size();
      if (despues >= cuerpo.size()) {
        return std::nullopt;
      }
      const char siguiente = cuerpo[despues];
      if (siguiente != '>' && siguiente != '/' && siguiente != ' ') {
        continue;
      }
      const std::size_t mayor = cuerpo.find('>', despues);
      if (mayor == std::string_view::npos) {
        return std::nullopt;
      }
      if (cuerpo[mayor - 1] == '/') {
        return std::string_view();
      }
      const std::size_t fin = cuerpo.find(cierra, mayor + 1);
      if (fin == std::string_view::npos) {
        return std::nullopt;
      }
      return cuerpo.substr(mayor + 1, fin - mayor - 1);
    }
    return std::nullopt;
  }

  static std::string escapar(std::string_view texto) {
    std::string salida;
    for (const char c : texto) {
      switch (c) {
        case '&': salida += "&amp;"; break;
        case '<': salida += "&lt;"; break;
        case '>': salida += "&gt;"; break;
        case '"': salida += "&quot;"; break;
        default: salida += c;
      }
    }
    return salida;
  }

  static const char* frase(int estado) {
    switch (estado) {
      case 200: return "OK";
      case 400: return "Bad Request";
      case 404: return "Not Found";
      case 405: return "Method Not Allowed";
      case 411: return "Length Required";
      case 413: return "Request Entity Too Large";
      case 501: return "Not Implemented";
      default: return "Internal Server Error";
    }
  }

  static const char* nombre_de_error(int codigo) {
    switch (codigo) {
      case 401: return "Invalid Action";
      case 402: return "Invalid Args";
      case 713: return "SpecifiedArrayIndexInvalid";
      case 714: return "NoSuchEntryInArray";
      case 716: return "WildCardNotPermittedInExtPort";
      case 718: return "ConflictInMappingEntry";
      case 725: return "OnlyPermanentLeasesSupported";
      default: return "Action Failed";
    }
  }

  static std::string http(int estado, const std::string& cuerpo) {
    return "HTTP/1.1 " + std::to_string(estado) + " " + frase(estado) +
           "\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nConnection: close\r\n"
           "Server: Windows/5.1 UPnP/1.0 ModemDePrueba/1.0\r\nContent-Length: " +
           std::to_string(cuerpo.size()) + "\r\n\r\n" + cuerpo;
  }

  static std::string sobre(const std::string& interior) {
    return "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
           "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>" +
           interior + "</s:Body></s:Envelope>\r\n";
  }

  static std::string campo(const std::string& nombre, std::string_view valor) {
    return "<" + nombre + ">" + escapar(valor) + "</" + nombre + ">";
  }

  static std::string respuesta_soap(const std::string& accion, const std::string& campos) {
    return http(200, sobre("<u:" + accion + "Response xmlns:u=\"" + kServicio + "\">" + campos + "</u:" + accion +
                           "Response>"));
  }

  static std::string error_upnp(int codigo) {
    return http(500, sobre("<s:Fault><faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring><detail>"
                           "<UPnPError xmlns=\"urn:schemas-upnp-org:control-1-0\"><errorCode>" +
                           std::to_string(codigo) + "</errorCode><errorDescription>" + nombre_de_error(codigo) +
                           "</errorDescription></UPnPError></detail></s:Fault>"));
  }

  std::string descripcion() const {
    std::string control = kRutaControl;
    {
      const std::lock_guard<std::mutex> cerrojo(mutex_);
      if (!host_de_control_.empty()) {
        control = "http://" + host_de_control_ + ":" + std::to_string(puerto_http_) + kRutaControl;
      }
    }
    return std::string("<?xml version=\"1.0\"?>\r\n<root xmlns=\"urn:schemas-upnp-org:device-1-0\">"
                       "<specVersion><major>1</major><minor>0</minor></specVersion><device>"
                       "<deviceType>") +
           kRouter + "</deviceType><friendlyName>Modem de prueba</friendlyName>"
                     "<manufacturer>Ventrik</manufacturer><modelName>Modem de prueba</modelName><UDN>" +
           kUuid + "</UDN><deviceList><device>"
                   "<deviceType>urn:schemas-upnp-org:device:WANDevice:1</deviceType>"
                   "<friendlyName>WANDevice</friendlyName><UDN>" +
           kUuid + "-1</UDN><serviceList><service>"
                   "<serviceType>urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1</serviceType>"
                   "<serviceId>urn:upnp-org:serviceId:WANCommonIFC1</serviceId>"
                   "<controlURL>/ctl/CmnIfCfg</controlURL><eventSubURL>/evt/CmnIfCfg</eventSubURL>"
                   "<SCPDURL>/WANCfg.xml</SCPDURL></service></serviceList><deviceList><device>"
                   "<deviceType>urn:schemas-upnp-org:device:WANConnectionDevice:1</deviceType>"
                   "<friendlyName>WANConnectionDevice</friendlyName><UDN>" +
           kUuid + "-2</UDN><serviceList><service><serviceType>" + kServicio +
           "</serviceType><serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId><controlURL>" + control +
           "</controlURL><eventSubURL>/evt/IPConn</eventSubURL><SCPDURL>/WANIPCn.xml</SCPDURL>"
           "</service></serviceList></device></deviceList></device></deviceList></device></root>\r\n";
  }

  static std::optional<Clave> clave_de(std::string_view cuerpo) {
    const auto puerto = numero(valor_de(cuerpo, "NewExternalPort").value_or(std::string_view()), 65535);
    const std::string_view protocolo = valor_de(cuerpo, "NewProtocol").value_or(std::string_view());
    if (!puerto || (protocolo != "TCP" && protocolo != "UDP")) {
      return std::nullopt;
    }
    return Clave(static_cast<std::uint16_t>(*puerto), std::string(protocolo));
  }

  static std::string datos_de(const Reenvio& datos) {
    return campo("NewInternalPort", std::to_string(datos.puerto_interno)) +
           campo("NewInternalClient", datos.cliente) + campo("NewEnabled", "1") +
           campo("NewPortMappingDescription", datos.descripcion) +
           campo("NewLeaseDuration", std::to_string(datos.duracion));
  }

  std::string agregar(std::string_view cuerpo) {
    const auto clave = clave_de(cuerpo);
    const auto interno = numero(valor_de(cuerpo, "NewInternalPort").value_or(std::string_view()), 65535);
    const std::string_view cliente = valor_de(cuerpo, "NewInternalClient").value_or(std::string_view());
    const auto duracion = numero(valor_de(cuerpo, "NewLeaseDuration").value_or(std::string_view()), 0xFFFFFFFF);
    if (clave && clave->first == 0) {
      return error_upnp(716);
    }
    if (!clave || !interno || *interno == 0 || !es_ipv4(cliente) || !duracion) {
      return error_upnp(402);
    }
    if (falla_udp_ != 0 && clave->second == "UDP") {
      return error_upnp(falla_udp_);
    }
    if (solo_permanentes_ && *duracion != 0) {
      return error_upnp(725);
    }
    const std::string texto(valor_de(cuerpo, "NewPortMappingDescription").value_or(std::string_view()));
    const std::lock_guard<std::mutex> cerrojo(mutex_);
    const auto existente = reenvios_.find(*clave);
    if (existente != reenvios_.end() && existente->second.cliente != cliente) {
      return error_upnp(718);
    }
    reenvios_[*clave] = Reenvio{std::string(cliente), static_cast<std::uint16_t>(*interno), texto, *duracion};
    return respuesta_soap("AddPortMapping", "");
  }

  std::string atender_soap(std::string_view accion_completa, std::string_view cuerpo) {
    ++soap_;
    if (accion_completa.size() >= 2 && accion_completa.front() == '"' && accion_completa.back() == '"') {
      accion_completa = accion_completa.substr(1, accion_completa.size() - 2);
    }
    const std::size_t numeral = accion_completa.find('#');
    if (numeral == std::string_view::npos || accion_completa.substr(0, numeral) != kServicio) {
      return error_upnp(401);
    }
    const std::string accion(accion_completa.substr(numeral + 1));
    if (accion == "GetExternalIPAddress") {
      return respuesta_soap(accion, campo("NewExternalIPAddress", ip_externa_));
    }
    if (accion == "GetStatusInfo") {
      return respuesta_soap(accion, campo("NewConnectionStatus", "Connected") +
                                        campo("NewLastConnectionError", "ERROR_NONE") + campo("NewUptime", "1"));
    }
    if (accion == "AddPortMapping") {
      return agregar(cuerpo);
    }
    if (accion == "GetGenericPortMappingEntry") {
      const auto indice =
          numero(valor_de(cuerpo, "NewPortMappingIndex").value_or(std::string_view()), 0xFFFFFFFF);
      if (!indice) {
        return error_upnp(402);
      }
      const std::lock_guard<std::mutex> cerrojo(mutex_);
      if (*indice >= reenvios_.size()) {
        return error_upnp(713);
      }
      const auto elegido = std::next(reenvios_.begin(), static_cast<std::ptrdiff_t>(*indice));
      return respuesta_soap(accion, campo("NewRemoteHost", "") +
                                        campo("NewExternalPort", std::to_string(elegido->first.first)) +
                                        campo("NewProtocol", elegido->first.second) + datos_de(elegido->second));
    }
    if (accion == "GetSpecificPortMappingEntry" && falla_consulta_ != 0) {
      return error_upnp(falla_consulta_);
    }
    if (accion != "GetSpecificPortMappingEntry" && accion != "DeletePortMapping") {
      return error_upnp(401);
    }
    const auto clave = clave_de(cuerpo);
    if (!clave) {
      return error_upnp(402);
    }
    const std::lock_guard<std::mutex> cerrojo(mutex_);
    const auto encontrado = reenvios_.find(*clave);
    if (encontrado == reenvios_.end()) {
      return error_upnp(714);
    }
    if (accion == "DeletePortMapping") {
      reenvios_.erase(encontrado);
      return respuesta_soap(accion, "");
    }
    return respuesta_soap(accion, datos_de(encontrado->second));
  }

  std::optional<std::string> responder(const std::string& entrada) {
    const std::size_t fin = entrada.find("\r\n\r\n");
    if (fin == std::string::npos) {
      return entrada.size() > kTope ? std::optional<std::string>(http(413, "")) : std::nullopt;
    }
    const std::string_view bloque = std::string_view(entrada).substr(0, fin);
    const std::string_view linea = bloque.substr(0, bloque.find("\r\n"));
    const std::size_t espacio = linea.find(' ');
    const std::size_t segundo = espacio == std::string_view::npos ? espacio : linea.find(' ', espacio + 1);
    if (segundo == std::string_view::npos || linea.substr(segundo + 1, 7) != "HTTP/1.") {
      return http(400, "");
    }
    const std::string_view metodo = linea.substr(0, espacio);
    const std::string_view ruta = linea.substr(espacio + 1, segundo - espacio - 1);
    if (!cabeceras(bloque, "Transfer-Encoding").empty()) {
      return http(501, "");
    }
    const auto largos = cabeceras(bloque, "Content-Length");
    if (largos.size() > 1) {
      return http(400, "");
    }
    std::uint64_t largo = 0;
    if (largos.size() == 1) {
      const auto leido = numero(largos.front(), 0xFFFFFFFF);
      if (!leido) {
        return http(400, "");
      }
      largo = *leido;
    } else if (metodo == "POST") {
      return http(411, "");
    }
    const std::uint64_t total = fin + 4 + largo;
    if (total > kTope) {
      return http(413, "");
    }
    if (entrada.size() < total) {
      return std::nullopt;
    }
    if (metodo == "GET") {
      if (ruta == kRutaDescripcion && sin_fin_) {
        return std::string("HTTP/1.1 200 OK\r\nContent-Type: text/xml\r\nConnection: close\r\n\r\n<?xml version=\"1.0\"?><root>");
      }
      return ruta == kRutaDescripcion ? http(200, descripcion()) : http(404, "");
    }
    if (metodo != "POST") {
      return http(405, "");
    }
    if (ruta != kRutaControl) {
      return http(404, "");
    }
    const auto acciones = cabeceras(bloque, "SOAPAction");
    if (acciones.size() != 1) {
      return error_upnp(401);
    }
    return atender_soap(acciones.front(), std::string_view(entrada).substr(fin + 4, static_cast<std::size_t>(largo)));
  }

  static std::optional<std::string> st_pedido(std::string_view datagrama) {
    const std::size_t fin = datagrama.find("\r\n\r\n");
    if (fin == std::string_view::npos || datagrama.substr(0, 21) != "M-SEARCH * HTTP/1.1\r\n") {
      return std::nullopt;
    }
    const std::string_view bloque = datagrama.substr(0, fin);
    const auto man = cabeceras(bloque, "MAN");
    const auto st = cabeceras(bloque, "ST");
    if (man.size() != 1 || man.front() != "\"ssdp:discover\"" || st.size() != 1) {
      return std::nullopt;
    }
    if (st.front() == "ssdp:all" || st.front() == kRouter) {
      return std::string(kRouter);
    }
    if (st.front() == "upnp:rootdevice") {
      return std::string(st.front());
    }
    return std::nullopt;
  }

  void atender_ssdp(std::vector<char>& datagrama) {
    sockaddr_in origen{};
    int largo = static_cast<int>(sizeof(origen));
    const int leidos = recvfrom(udp_.get(), datagrama.data(), static_cast<int>(datagrama.size()), 0,
                                reinterpret_cast<sockaddr*>(&origen), &largo);
    if (leidos <= 0 || largo != static_cast<int>(sizeof(origen)) || origen.sin_family != AF_INET) {
      return;
    }
    const auto st = st_pedido(std::string_view(datagrama.data(), static_cast<std::size_t>(leidos)));
    if (!st) {
      return;
    }
    const std::string respuesta = "HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=120\r\nST: " + *st +
                                  "\r\nUSN: " + kUuid + "::" + *st +
                                  "\r\nEXT:\r\nSERVER: Windows/5.1 UPnP/1.0 ModemDePrueba/1.0\r\nLOCATION: " +
                                  url_de_descripcion() + "\r\n\r\n";
    sendto(udp_.get(), respuesta.data(), static_cast<int>(respuesta.size()), 0,
           reinterpret_cast<const sockaddr*>(&origen), largo);
  }

  void aceptar(std::vector<Conexion>& conexiones) {
    Enchufe nuevo(accept(escucha_.get(), nullptr, nullptr));
    u_long sin_trabarse = 1;
    if (!nuevo.valido() || ioctlsocket(nuevo.get(), FIONBIO, &sin_trabarse) != 0) {
      return;
    }
    Conexion conexion;
    conexion.enchufe = std::move(nuevo);
    conexion.hasta = std::chrono::steady_clock::now() + kLimitePorConexion;
    conexiones.push_back(std::move(conexion));
  }

  void leer(Conexion& conexion) {
    std::array<char, 4096> trozo{};
    const int leidos = recv(conexion.enchufe.get(), trozo.data(), static_cast<int>(trozo.size()), 0);
    if (leidos == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
      return;
    }
    if (leidos <= 0) {
      conexion.enchufe.cerrar();
      return;
    }
    if (conexion.estado != Estado::leyendo) {
      return;
    }
    conexion.entrada.append(trozo.data(), static_cast<std::size_t>(leidos));
    auto respuesta = responder(conexion.entrada);
    if (respuesta) {
      conexion.sin_fin = sin_fin_ && conexion.entrada.rfind("GET ", 0) == 0;
      if (conexion.sin_fin) {
        conexion.hasta = std::chrono::steady_clock::time_point::max();
      }
      conexion.salida = std::move(*respuesta);
      conexion.estado = Estado::respondiendo;
      std::string().swap(conexion.entrada);
    }
  }

  void escribir(Conexion& conexion) {
    const std::size_t resta = conexion.salida.size() - conexion.enviado;
    const int enviados = send(conexion.enchufe.get(), conexion.salida.data() + conexion.enviado,
                              static_cast<int>(resta > kTope ? kTope : resta), 0);
    if (enviados == SOCKET_ERROR) {
      if (WSAGetLastError() != WSAEWOULDBLOCK) {
        conexion.enchufe.cerrar();
      }
      return;
    }
    conexion.enviado += static_cast<std::size_t>(enviados);
    if (conexion.enviado == conexion.salida.size() && conexion.sin_fin && seguir_) {
      conexion.salida.assign(16 * 1024, ' ');
      conexion.enviado = 0;
    } else if (conexion.enviado == conexion.salida.size()) {
      shutdown(conexion.enchufe.get(), SD_SEND);
      conexion.estado = Estado::cerrando;
    }
  }

  void atender() {
    std::vector<Conexion> conexiones;
    std::vector<char> datagrama(kTope);
    while (seguir_) {
      fd_set lectura;
      fd_set escritura;
      FD_ZERO(&lectura);
      FD_ZERO(&escritura);
      FD_SET(udp_.get(), &lectura);
      if (conexiones.size() < kConexionesMaximas) {
        FD_SET(escucha_.get(), &lectura);
      }
      for (const auto& conexion : conexiones) {
        fd_set* conjunto = conexion.estado == Estado::respondiendo ? &escritura : &lectura;
        FD_SET(conexion.enchufe.get(), conjunto);
      }
      timeval espera{0, 20000};
      if (select(0, &lectura, &escritura, nullptr, &espera) == SOCKET_ERROR) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        continue;
      }
      if (FD_ISSET(udp_.get(), &lectura)) {
        atender_ssdp(datagrama);
      }
      const auto ahora = std::chrono::steady_clock::now();
      for (auto& conexion : conexiones) {
        if (FD_ISSET(conexion.enchufe.get(), &lectura)) {
          leer(conexion);
        } else if (FD_ISSET(conexion.enchufe.get(), &escritura)) {
          escribir(conexion);
        }
        if (ahora >= conexion.hasta) {
          conexion.enchufe.cerrar();
        }
      }
      conexiones.erase(std::remove_if(conexiones.begin(), conexiones.end(),
                                      [](const Conexion& conexion) { return !conexion.enchufe.valido(); }),
                       conexiones.end());
      if (FD_ISSET(escucha_.get(), &lectura)) {
        aceptar(conexiones);
      }
    }
  }

  std::atomic<bool> seguir_{true};
  std::atomic<bool> solo_permanentes_{false};
  std::atomic<bool> sin_fin_{false};
  std::atomic<int> falla_udp_{0};
  std::atomic<int> falla_consulta_{0};
  std::atomic<std::size_t> soap_{0};
  std::string host_de_control_;
  bool ok_ = false;
  std::string ip_externa_;
  Enchufe udp_;
  Enchufe escucha_;
  std::uint16_t puerto_ssdp_ = 0;
  std::uint16_t puerto_http_ = 0;
  mutable std::mutex mutex_;
  std::map<Clave, Reenvio> reenvios_;
  std::thread hilo_;
};

}

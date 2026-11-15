#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/relay.h"
#include "common/texto.h"
#include "common/textos.h"
#include "relay/consultas.h"
#include "relay/filtros.h"

using namespace ventrik::protocolo;
namespace cifrado = ventrik::cifrado;
namespace red = ventrik::red;
namespace relay = ventrik::relay;
namespace servidor = ventrik::servidor;

namespace {

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

template <typename Bytes>
bool iguales(const Bytes& a, gsl::span<const std::uint8_t> b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end());
}

void probar_saludo(gsl::span<const std::uint8_t> datos) {
  if (!datos.empty()) {
    const ClaseDeSaludo clase = clase_de_saludo(datos[0]);
    exigir(clase <= ClaseDeSaludo::invalido);
  }
  const auto saludo = leer_saludo(datos);
  if (!saludo) {
    return;
  }
  exigir(saludo->clase == ClaseDeSaludo::puente || saludo->clase == ClaseDeSaludo::datos ||
         saludo->clase == ClaseDeSaludo::prueba);
  exigir(iguales(armar_saludo(*saludo), datos));
}

void probar_numero(gsl::span<const std::uint8_t> datos) {
  const auto separado = separar_numero(datos);
  const auto cabeza = datos.first(std::min(datos.size(), kBytesNumeroDeVoz));
  const bool sin_numero = cabeza.size() == kBytesNumeroDeVoz &&
                          std::all_of(cabeza.begin(), cabeza.end(), [](std::uint8_t byte) { return byte == 0; });
  if (!separado) {
    exigir(datos.size() < 9 || datos.size() > kMaximoDatagrama + kBytesNumeroDeVoz || sin_numero);
    if (const auto control = leer_control_udp(datos)) {
      exigir(sin_numero);
      exigir(iguales(armar_control_udp(*control), datos));
    }
    return;
  }
  exigir(separado->numero != kSinNumero && !sin_numero);
  exigir(separado->resto.size() + kBytesNumeroDeVoz == datos.size());
  exigir(!leer_control_udp(datos));
  std::vector<std::uint8_t> salida;
  exigir(poner_numero(separado->numero, separado->resto, salida) == (separado->resto.size() <= kMaximoDatagrama));
  if (!salida.empty()) {
    exigir(iguales(salida, datos));
  }
}

void probar_control(gsl::span<const std::uint8_t> datos) {
  const auto control = leer_control_udp(datos);
  if (!control) {
    return;
  }
  exigir(datos.size() == (control->tipo == TipoDeControlUdp::aviso ? 9u : 41u));
  exigir(iguales(armar_control_udp(*control), datos));
}

void probar_pregunta(gsl::span<const std::uint8_t> datos) {
  const auto pregunta = leer_pregunta(datos);
  if (!pregunta) {
    return;
  }
  exigir(iguales(armar_pregunta(*pregunta), datos));
}

void probar_respuesta(gsl::span<const std::uint8_t> datos) {
  const auto respuesta = leer_respuesta(datos);
  if (!respuesta) {
    return;
  }
  exigir(datos.size() <= kBytesPreguntaRedLocal);
  exigir(respuesta->puerto >= 1024 && ventrik::es_nombre_valido(respuesta->nombre));
  exigir(iguales(armar_respuesta(*respuesta), datos));
}

template <typename... Mensajes>
void probar_consultas(gsl::span<const std::uint8_t> cuerpo) {
  const auto revisar = [cuerpo](auto mensaje) {
    if (const auto leido = leer_mensaje<decltype(mensaje)>(cuerpo)) {
      Escritor escritor;
      escribir(escritor, *leido);
      exigir(escritor.ok());
      exigir(iguales(escritor.datos(), cuerpo));
    }
  };
  (revisar(Mensajes{}), ...);
}

void probar_cuentas(gsl::span<const std::uint8_t> datos) {
  if (datos.size() < kBytesDesafioRelay + 32 + 9) {
    return;
  }
  const auto desafio = datos.first(kBytesDesafioRelay);
  ventrik::cifrado::Huella::Bytes huella{};
  const auto bytes_de_huella = datos.subspan(kBytesDesafioRelay, huella.size());
  std::copy(bytes_de_huella.begin(), bytes_de_huella.end(), huella.begin());
  Lector lector(datos.subspan(kBytesDesafioRelay + 32));
  const std::uint64_t prueba = lector.leer_u64();
  const std::uint8_t dificultad = lector.leer_u8();
  const bool vale = prueba_de_trabajo_valida(desafio, huella, prueba, dificultad);
  exigir(!vale || dificultad <= kDificultadMaxima);
  exigir(dificultad != 0 || vale);
  exigir(!prueba_de_trabajo_valida(datos.first(kBytesDesafioRelay - 1), huella, prueba, 0));
  exigir(lo_que_firma_el_servidor(huella, desafio).size() == sizeof(kEtiquetaAnotarse) - 1 + 64);
  exigir(lo_que_firma_el_servidor(huella, datos.first(kBytesDesafioRelay + 1)).empty());
}

void probar_permitidos(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  const auto tipo = static_cast<TipoMensaje>(lector.leer_u16());
  const auto lado = static_cast<LadoDeConsulta>(lector.leer_u8() % 4);
  const bool anotado = (lector.leer_u8() & 1) != 0;
  const bool permitido = permitido_en_consultas(tipo, lado, anotado);
  exigir(!permitido || lado <= LadoDeConsulta::programa);
  exigir(!permitido || lado != LadoDeConsulta::programa || !anotado);
  exigir(!permitido || static_cast<std::uint16_t>(tipo) <= static_cast<std::uint16_t>(TipoMensaje::relay_negado));
}

red::Direccion ip_local(std::uint32_t n, std::uint16_t puerto) {
  red::Direccion direccion;
  direccion.ipv4 = 0x7F000000u | n;
  direccion.puerto = puerto;
  return direccion;
}

std::vector<std::uint8_t> copiar(gsl::span<const std::uint8_t> bytes) {
  return std::vector<std::uint8_t>(bytes.begin(), bytes.end());
}

std::uint64_t milisegundos(relay::Instante ahora) {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(ahora.time_since_epoch()).count());
}

void probar_vigia(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  relay::VigiaTls vigia;
  bool cortado = false;
  while (lector.restante() > 0) {
    const auto pedazo = lector.leer_bytes(std::min<std::size_t>(lector.leer_u8() % 64 + 1, lector.restante()));
    const bool paso = vigia.pasar(pedazo);
    exigir(!cortado || !paso);
    cortado = cortado || !paso;
  }
}

void probar_dtls(gsl::span<const std::uint8_t> datos) {
  const auto revisar = [](gsl::span<const std::uint8_t> bytes) {
    if (relay::parece_dtls(bytes)) {
      exigir(bytes.size() >= 13 && bytes[0] >= 20 && bytes[0] <= 25 && bytes[1] == 0xFE &&
             (bytes[2] == 0xFD || bytes[2] == 0xFF));
    }
  };
  revisar(datos);
  if (const auto separado = separar_numero(datos)) {
    revisar(separado->resto);
  }
}

void probar_voz(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  relay::VozDelRelay voz(4);
  std::array<std::array<std::uint8_t, kBytesTestigo>, 2> testigos{};
  testigos[0].fill(1);
  testigos[1].fill(2);
  const std::array<red::Direccion, 6> origenes{ip_local(1, 5000), ip_local(2, 5000), ip_local(1, 6000),
                                               ip_local(3, 5000), ip_local(4, 5000), ip_local(7, 5000)};
  std::array<bool, 6> mando{};
  std::array<bool, 6> con_eco{};
  std::array<std::uint64_t, 6> recibido{};
  std::array<std::uint64_t, 6> enviado{};
  std::vector<std::uint8_t> ultima_ida;
  std::vector<std::uint8_t> ida_de_voz;
  relay::Instante ahora{std::chrono::hours(1)};
  while (lector.restante() > 0) {
    const std::uint8_t op = lector.leer_u8();
    const std::uint32_t servidor = 1u + (op >> 4) % 2u;
    switch (op % 8) {
      case 0:
        if ((op & 8u) != 0) {
          voz.servidor_nuevo(servidor, testigos[servidor - 1], origenes[(op >> 5) % origenes.size()]);
        } else {
          voz.servidor_nuevo(servidor, testigos[servidor - 1]);
        }
        break;
      case 1:
        voz.servidor_fuera(servidor);
        break;
      case 2: {
        const std::uint64_t numero = 1u + lector.leer_u8() % 6u;
        const std::uint8_t persona = lector.leer_u8() % 3u;
        voz.alta(servidor, numero, persona, persona < 2 ? origenes[persona] : ip_local(9, 0), ahora);
        break;
      }
      case 3:
        voz.baja(servidor, 1u + lector.leer_u8() % 6u);
        break;
      case 4:
        voz.baja_del_puente(lector.leer_u8() % 3u);
        break;
      case 5:
        ahora += std::chrono::seconds(lector.leer_u8());
        voz.vencer(ahora);
        break;
      default: {
        const std::size_t cual = lector.leer_u8() % origenes.size();
        std::vector<std::uint8_t> datagrama;
        ControlUdp control;
        switch ((op >> 5) % 7) {
          case 0:
            control.tipo = TipoDeControlUdp::testigo;
            std::copy(testigos[servidor - 1].begin(), testigos[servidor - 1].end(), control.valor.begin());
            datagrama = armar_control_udp(control);
            break;
          case 1:
            datagrama = ultima_ida;
            if (datagrama.size() > 8) {
              datagrama[8] = static_cast<std::uint8_t>(TipoDeControlUdp::eco);
            }
            break;
          case 2:
            datagrama = armar_control_udp(control);
            break;
          case 3: {
            std::vector<std::uint8_t> resto{22, 0xFE, 0xFD, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
            const auto cola = lector.leer_bytes(std::min<std::size_t>(lector.leer_u8() % 64, lector.restante()));
            resto.insert(resto.end(), cola.begin(), cola.end());
            poner_numero(1u + lector.leer_u8() % 6u, resto, datagrama);
            break;
          }
          case 5:
          case 6:
            datagrama = ida_de_voz;
            if (datagrama.size() == kBytesControlDeVoz) {
              datagrama[kBytesNumeroDeVoz + 1] = static_cast<std::uint8_t>(TipoDeControlUdp::eco);
              if ((op >> 5) % 7 == 6) {
                datagrama.back() ^= 1u;
              } else {
                con_eco[cual] = true;
              }
            }
            break;
          default:
            datagrama = copiar(lector.leer_bytes(std::min<std::size_t>(lector.leer_u8() % 64, lector.restante())));
            break;
        }
        mando[cual] = true;
        const auto& origen = origenes[cual];
        bool de_servidor = false;
        for (std::uint32_t s = 1; s <= 2; ++s) {
          de_servidor = de_servidor || voz.camino_de(s) == origen;
        }
        const relay::Reenvio reenvio = voz.recibir(origen, datagrama, ahora);
        if (!reenvio.destino) {
          break;
        }
        const auto destino = std::find(origenes.begin(), origenes.end(), *reenvio.destino);
        exigir(destino != origenes.end() && mando[static_cast<std::size_t>(destino - origenes.begin())]);
        if (!reenvio.es_voz) {
          const auto de_voz = separar_numero(reenvio.datos);
          if (de_voz && leer_control_de_voz(de_voz->resto)) {
            exigir(*reenvio.destino == origen && reenvio.datos.size() <= datagrama.size());
            ida_de_voz = copiar(reenvio.datos);
          } else {
            ultima_ida = copiar(reenvio.datos);
          }
          break;
        }
        exigir(reenvio.datos.size() == datagrama.size());
        const std::size_t d = static_cast<std::size_t>(destino - origenes.begin());
        if (de_servidor) {
          exigir(voz.camino_de(reenvio.servidor) == origen);
          enviado[d] += reenvio.datos.size();
          exigir(d < 3 || con_eco[d] || enviado[d] <= recibido[d]);
        } else {
          exigir(voz.camino_de(reenvio.servidor) == *reenvio.destino);
          recibido[cual] += datagrama.size();
        }
        break;
      }
    }
  }
}

void probar_tabla(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  relay::OpcionesRelay opciones;
  opciones.servidores = 4;
  opciones.anotaciones_por_minuto = 600;
  opciones.cesion_tras = std::chrono::seconds(5);
  relay::Instante ahora{std::chrono::hours(1)};
  relay::TablaDeServidores tabla(opciones, ahora);
  relay::Codigos codigos(3, 5);
  std::set<std::uint32_t> con_codigo;
  std::map<std::uint8_t, relay::PruebaLenta> pruebas;
  std::uint32_t consulta = 0;
  while (lector.restante() > 0) {
    const std::uint8_t op = lector.leer_u8();
    const std::uint8_t n = lector.leer_u8();
    const std::uint32_t servidor = 1u + (n >> 3) % 4u;
    relay::HuellaLenta lenta{};
    lenta.fill(n % 8u);
    switch (op % 8) {
      case 0: {
        std::map<std::uint32_t, std::uint16_t> admitidas;
        for (const auto& anotado : tabla.todos()) {
          admitidas[anotado->consulta] = anotado->admitidas;
        }
        if (const auto lugar = tabla.lugar_para_ceder(ahora)) {
          exigir(*lugar < tabla.cantidad() && tabla.todos()[*lugar]->admitidas == 0);
        }
        cifrado::Huella::Bytes huella{};
        huella.fill(n % 8u);
        const auto resultado = tabla.anotar(huella, ip_local(1u + (n >> 3) % 6u, 0), ++consulta, ahora);
        if (resultado.consulta_cedida) {
          const auto cedida = admitidas.find(*resultado.consulta_cedida);
          exigir(cedida != admitidas.end() && cedida->second == 0);
        }
        break;
      }
      case 1:
        tabla.quitar(1u + n % 8u);
        break;
      case 2:
        tabla.contar_admitidas(1u + n % 8u, lector.leer_u8() % 3u, ahora);
        break;
      case 3:
        ahora += std::chrono::seconds(n);
        codigos.vencer(milisegundos(ahora));
        break;
      case 4: {
        RelayAnotarCodigo pedido;
        pedido.huella_lenta = lenta;
        pedido.vence_ms = lector.leer_u64();
        pedido.prueba.fill(lector.leer_u8());
        if (codigos.anotar(servidor, pedido, milisegundos(ahora))) {
          con_codigo.insert(servidor);
          pruebas[static_cast<std::uint8_t>(n % 8u)] = pedido.prueba;
        }
        break;
      }
      case 5:
        codigos.quitar(servidor, lenta);
        break;
      case 6:
        codigos.quitar_de(servidor);
        con_codigo.erase(servidor);
        break;
      default:
        if (const auto encontrado = codigos.buscar(lenta, milisegundos(ahora))) {
          exigir(con_codigo.count(*encontrado) == 1);
          exigir(codigos.prueba_de(lenta) == pruebas[static_cast<std::uint8_t>(n % 8u)]);
        }
        break;
    }
    exigir(tabla.cantidad() <= opciones.servidores);
    exigir(codigos.cantidad() <= 5);
  }
}

struct Banco {
  Banco()
      : t0(std::chrono::hours(1)),
        huella_relay(cifrado::Huella::Bytes{}),
        tabla(opciones, t0),
        puentes(opciones),
        pruebas(opciones, t0),
        proteccion(opciones.proteccion),
        registro(ventrik::elegir_idioma("es"), [](const std::string&) {}),
        redes(1) {}
  Banco(const Banco&) = delete;
  Banco& operator=(const Banco&) = delete;

  relay::OpcionesRelay opciones;
  relay::Instante t0;
  cifrado::Huella huella_relay;
  relay::TablaDeServidores tabla;
  relay::Puentes puentes;
  relay::VozDelRelay voz;
  relay::Codigos codigos;
  relay::PruebasDePuerto pruebas;
  servidor::Proteccion proteccion;
  relay::RegistroDelRelay registro;
  std::vector<red::Subred> redes;
  std::vector<std::unique_ptr<relay::Consulta>> consultas;
  std::map<red::ClaveDeIp, servidor::Cubeta> busquedas;
};

constexpr std::array<TipoMensaje, 23> kTiposDeConsulta{
    TipoMensaje::ping,           TipoMensaje::pong,
    TipoMensaje::hola,           RelayDesafio::kTipo,
    RelayAnotar::kTipo,          RelayAnotado::kTipo,
    RelayPersonaNueva::kTipo,    RelayAdmitida::kTipo,
    RelayCortar::kTipo,          RelayTestigo::kTipo,
    RelayAltaDeVoz::kTipo,       RelayBajaDeVoz::kTipo,
    RelayPedirIp::kTipo,         RelayIp::kTipo,
    RelayPedirPrueba::kTipo,     RelayNumeroDePrueba::kTipo,
    RelayProbar::kTipo,          RelayResultadoDePrueba::kTipo,
    RelayAnotarCodigo::kTipo,    RelayQuitarCodigo::kTipo,
    RelayBuscarCodigo::kTipo,    RelayCodigo::kTipo,
    RelayNegado::kTipo};

void probar_atender(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  Banco banco;
  relay::Contexto contexto{banco.opciones, banco.huella_relay, banco.tabla,      banco.puentes,
                           banco.voz,      banco.codigos,      banco.pruebas,    banco.proteccion,
                           banco.registro, banco.redes,        banco.consultas,  banco.busquedas};
  relay::Instante ahora = banco.t0;
  for (std::uint32_t id = 1; id <= 4; ++id) {
    banco.consultas.push_back(std::make_unique<relay::Consulta>(id, ip_local(id, 40000)));
    relay::Consulta& consulta = *banco.consultas.back();
    consulta.lado = static_cast<LadoDeConsulta>(std::min<std::uint32_t>(id - 1, 2));
    if (consulta.lado == LadoDeConsulta::servidor) {
      relay::al_cifrar(consulta, contexto, ahora);
    }
  }
  relay::Consulta& anotada = *banco.consultas.back();
  anotada.lado = LadoDeConsulta::servidor;
  const auto resultado = banco.tabla.anotar(cifrado::Huella::Bytes{}, anotada.conexion.origen(), anotada.id, ahora);
  if (resultado.servidor != nullptr) {
    anotada.servidor = resultado.servidor->id;
    anotada.anotado = true;
    banco.voz.servidor_nuevo(anotada.servidor, resultado.servidor->testigo, anotada.conexion.origen());
  }
  while (lector.restante() > 0) {
    const std::uint8_t cual = lector.leer_u8();
    relay::Consulta* consulta = relay::consulta_por_id(contexto, 1u + cual % 4u);
    Marco marco;
    marco.tipo = (cual & 0x80) != 0 ? lector.leer_u16()
                                    : static_cast<std::uint16_t>(kTiposDeConsulta[lector.leer_u8() % kTiposDeConsulta.size()]);
    marco.cuerpo = copiar(lector.leer_bytes(std::min<std::size_t>(lector.leer_u8() % 96, lector.restante())));
    if (consulta == nullptr || consulta->conexion.cortada()) {
      continue;
    }
    const bool permitido =
        permitido_en_consultas(static_cast<TipoMensaje>(marco.tipo), consulta->lado, consulta->anotado);
    relay::atender(*consulta, marco, contexto, ahora);
    if (!permitido) {
      exigir(consulta->conexion.cortada());
    }
    ahora += std::chrono::milliseconds(lector.leer_u8() * 40);
  }
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  if (largo == 0) {
    return 0;
  }
  const gsl::span<const std::uint8_t> resto(datos + 1, largo - 1);
  switch (datos[0] % 13) {
    case 0:
      probar_saludo(resto);
      break;
    case 1:
      probar_numero(resto);
      break;
    case 2:
      probar_control(resto);
      break;
    case 3:
      probar_pregunta(resto);
      break;
    case 4:
      probar_respuesta(resto);
      break;
    case 5:
      probar_consultas<RelayDesafio, RelayAnotar, RelayAnotado, RelayPersonaNueva, RelayAdmitida, RelayCortar,
                       RelayTestigo, RelayAltaDeVoz, RelayBajaDeVoz, RelayPedirIp, RelayIp, RelayPedirPrueba,
                       RelayNumeroDePrueba, RelayProbar, RelayResultadoDePrueba, RelayAnotarCodigo,
                       RelayQuitarCodigo, RelayBuscarCodigo, RelayCodigo, RelayNegado>(resto);
      break;
    case 6:
      probar_cuentas(resto);
      break;
    case 7:
      probar_permitidos(resto);
      break;
    case 8:
      probar_vigia(resto);
      break;
    case 9:
      probar_dtls(resto);
      break;
    case 10:
      probar_voz(resto);
      break;
    case 11:
      probar_tabla(resto);
      break;
    default:
      probar_atender(resto);
      break;
  }
  return 0;
}

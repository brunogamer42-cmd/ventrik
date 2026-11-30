#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/clave.h"
#include "common/cifrado/inicio.h"
#include "common/protocol/marcos.h"
#include "common/textos.h"
#include "directory/base_directorio.h"
#include "directory/consultas_directorio.h"

using namespace ventrik;
using namespace ventrik::directorio;

namespace {

using Bytes = std::vector<std::uint8_t>;
using std::chrono::seconds;

constexpr std::size_t kClaves = 4;
constexpr std::array<std::uint8_t, 32> kDesafio = {0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40,
                                                    0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40,
                                                    0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40};
constexpr std::size_t kMaximoFichasLista = 2000;
constexpr std::size_t kMaximoPendientes = 200;

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

class Cursor {
 public:
  explicit Cursor(gsl::span<const std::uint8_t> datos) : datos_(datos) {}
  bool hay() const { return pos_ < datos_.size(); }
  std::uint8_t u8() { return hay() ? datos_[pos_++] : std::uint8_t{0}; }
  std::uint16_t u16() {
    const auto bajo = u8();
    return static_cast<std::uint16_t>(bajo | (u8() << 8));
  }
  Bytes tomar(std::size_t cuantos) {
    cuantos = std::min(cuantos, datos_.size() - pos_);
    Bytes salida(datos_.begin() + static_cast<std::ptrdiff_t>(pos_), datos_.begin() + static_cast<std::ptrdiff_t>(pos_ + cuantos));
    pos_ += cuantos;
    return salida;
  }

 private:
  gsl::span<const std::uint8_t> datos_;
  std::size_t pos_ = 0;
};

struct Servidor {
  std::optional<cifrado::Clave> clave;
  Huella huella{};
};

const cifrado::Inicio& iniciar() {
  static const cifrado::Inicio inicio;
  exigir(inicio.ok());
  return inicio;
}

const std::vector<Servidor>& servidores() {
  static const std::vector<Servidor> todos = [] {
    iniciar();
    std::vector<Servidor> lista;
    for (std::size_t i = 0; i < kClaves; ++i) {
      Servidor servidor;
      servidor.clave = cifrado::Clave::crear_nueva();
      exigir(servidor.clave.has_value());
      const auto huella = cifrado::huella_de_publica(servidor.clave->publica());
      exigir(huella.has_value());
      servidor.huella = huella->bytes();
      lista.push_back(std::move(servidor));
    }
    return lista;
  }();
  return todos;
}

std::unique_ptr<BaseDirectorio>& base() {
  static auto abierta = BaseDirectorio::abrir(L"");
  return abierta;
}

RegistroDelDirectorio& registro() {
  static RegistroDelDirectorio unico(elegir_idioma("es"), [](const std::string&) {});
  return unico;
}

red::Direccion direccion_de(Cursor& cursor) {
  const std::string texto = std::to_string(1 + cursor.u8() % 223) + "." + std::to_string(cursor.u8()) + "." +
                            std::to_string(cursor.u8() % 4) + "." + std::to_string(cursor.u8() % 16) + ":" +
                            std::to_string(1024 + cursor.u16() % 60000);
  auto leida = red::leer_direccion(texto);
  return leida ? *leida : red::Direccion{};
}

std::string nombre_de(Cursor& cursor) {
  std::string nombre = "Sala ";
  nombre.push_back(static_cast<char>('a' + cursor.u8() % 26));
  nombre.push_back(static_cast<char>('a' + cursor.u8() % 26));
  nombre.push_back(static_cast<char>('a' + cursor.u8() % 26));
  return nombre;
}

protocolo::FichaAnotada ficha_de(Cursor& cursor, const red::Direccion& origen) {
  protocolo::FichaAnotada anotada;
  anotada.ficha.nombre = nombre_de(cursor);
  anotada.ficha.descripcion = "Charla";
  anotada.ficha.categoria = protocolo::Categoria::charla;
  anotada.ficha.personas = cursor.u8() % 10;
  anotada.ficha.tope = 20;
  anotada.ficha.canales = {{"General", 4}};
  if (cursor.u8() & 1) {
    protocolo::RelayDeFicha relay;
    relay.camino.tipo = protocolo::TipoDeCamino::ipv4;
    relay.camino.direccion = direccion_de(cursor);
    relay.huella = servidores()[cursor.u8() % kClaves].huella;
    relay.huella[0] = static_cast<std::uint8_t>(cursor.u8() % 3);
    anotada.relay = relay;
    anotada.puerto = 0;
    anotada.ms_al_relay = 30;
  } else {
    anotada.puerto = static_cast<std::uint16_t>(1024 + cursor.u16() % 60000);
  }
  static_cast<void>(origen);
  return anotada;
}

struct Montaje {
  OpcionesDirectorio opciones;
  Instante arranque = Instante{} + std::chrono::hours(10);
  Instante ahora = arranque + seconds(400);
  Huella huella{};
  Libro libro{opciones, arranque};
  TopesDeLista listas{opciones, arranque};
  TopesDeConsultas consultas{opciones};
  relay::PruebasDePuerto pruebas{opciones.pruebas, arranque};
  servidor::Proteccion proteccion{opciones.proteccion};
  DondeEstoy donde;
  std::uint64_t ms_de_pared = 1700000000000ULL;
  ContextoDirectorio contexto{opciones, huella, libro, listas, consultas, pruebas, base().get(), registro(), proteccion, donde, ms_de_pared, false};
  std::set<Huella> conocidas;
  std::uint32_t siguiente_id = 1;

  Montaje() {
    huella[0] = 7;
    for (const auto& servidor : servidores()) {
      conocidas.insert(servidor.huella);
    }
  }

  void avanzar(std::uint16_t segundos) {
    ahora += seconds(segundos);
    ms_de_pared += static_cast<std::uint64_t>(segundos) * 1000;
    contexto.ms_de_pared = ms_de_pared;
  }
};

void revisar(Montaje& m, const ConsultaDirectorio* consulta) {
  if (consulta != nullptr) {
    exigir(consulta->conexion.por_enviar().size() <= relay::kMaximoSalidaConsulta);
  }
  const auto foto = m.libro.foto(m.ahora, m.ms_de_pared);
  exigir(foto != nullptr);
  exigir(foto->bytes <= protocolo::kMaximoBytesDeLista);
  std::size_t total = 0;
  std::map<red::ClaveDeIp, std::size_t> por_ip;
  for (const auto& marco : foto->marcos) {
    protocolo::Ensamblador ensamblador;
    gsl::span<const std::uint8_t> datos(marco);
    const auto leido = ensamblador.siguiente(datos);
    exigir(leido.has_value());
    const auto parte = protocolo::leer_mensaje<protocolo::DirectorioParteDeLista>(leido->cuerpo);
    exigir(parte.has_value());
    for (const auto& ficha : parte->fichas) {
      ++total;
      exigir(protocolo::es_ficha_publica_aceptable(ficha, protocolo::ReglasDeEnlace{}));
      exigir(!(ficha.relay && ficha.directo));
      const auto* anotada = m.libro.buscar(ficha.huella);
      exigir(anotada != nullptr);
      exigir(++por_ip[red::clave_de_ip(anotada->origen)] <= 4);
    }
  }
  exigir(total <= kMaximoFichasLista);
  exigir(m.libro.llenado().pendientes <= kMaximoPendientes);
  const auto proxima = m.libro.proxima_comprobacion();
  if (!proxima) {
    return;
  }
  bool hay_quieta = false;
  bool hay_comprobando = false;
  for (const auto& huella : m.conocidas) {
    const auto* anotada = m.libro.buscar(huella);
    if (anotada == nullptr || anotada->proxima_comprobacion != *proxima) {
      continue;
    }
    (anotada->comprobando ? hay_comprobando : hay_quieta) = true;
  }
  exigir(!hay_comprobando || hay_quieta);
}

void atender_marco(Montaje& m, std::unique_ptr<ConsultaDirectorio>& consulta, const protocolo::Marco& marco,
                   const red::Direccion& origen, Tarea tarea) {
  if (!consulta || consulta->conexion.cortada() || consulta->conexion.despedida()) {
    consulta = std::make_unique<ConsultaDirectorio>(m.siguiente_id++, origen);
    consulta->saludada = true;
    consulta->version = 12;
    consulta->tarea = tarea;
    consulta->desafio = kDesafio;
  }
  atender(*consulta, marco, m.contexto, m.ahora);
  if (consulta->foto) {
    seguir_lista(*consulta);
  }
  revisar(m, consulta.get());
}

void modo_marcos(Montaje& m, Cursor& cursor) {
  std::unique_ptr<ConsultaDirectorio> consulta;
  const red::Direccion origen = direccion_de(cursor);
  const auto tarea = static_cast<Tarea>(cursor.u8() % 5);
  while (cursor.hay()) {
    m.avanzar(cursor.u8());
    protocolo::Marco marco;
    const auto tipo = cursor.u8();
    marco.tipo = tipo < 16 ? static_cast<std::uint16_t>(112 + tipo % 11) : static_cast<std::uint16_t>(tipo | (cursor.u8() << 8));
    marco.cuerpo = cursor.tomar(cursor.u8());
    atender_marco(m, consulta, marco, origen, tarea);
  }
}

void modo_anotacion(Montaje& m, Cursor& cursor) {
  std::unique_ptr<ConsultaDirectorio> consulta;
  while (cursor.hay()) {
    m.avanzar(cursor.u8());
    const auto& servidor = servidores()[cursor.u8() % kClaves];
    const auto origen = direccion_de(cursor);
    protocolo::DirectorioAnotar mensaje;
    mensaje.clave = servidor.clave->publica();
    const auto firma = servidor.clave->firmar(protocolo::lo_que_se_firma(protocolo::kEtiquetaDirectorio, m.huella, kDesafio));
    exigir(firma.has_value());
    mensaje.firma = *firma;
    mensaje.ficha = ficha_de(cursor, origen);
    protocolo::Escritor escritor;
    escribir(escritor, mensaje);
    if (!escritor.ok()) {
      continue;
    }
    protocolo::Marco marco;
    marco.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_anotar);
    marco.cuerpo = escritor.datos();
    consulta.reset();
    atender_marco(m, consulta, marco, origen, Tarea::anotar);
  }
}

void modo_libro(Montaje& m, Cursor& cursor) {
  while (cursor.hay()) {
    m.avanzar(cursor.u16() % 700);
    Huella huella{};
    huella[0] = cursor.u8() % 12;
    huella[1] = cursor.u8() % 4;
    switch (cursor.u8() % 6) {
      case 0: {
        const auto origen = direccion_de(cursor);
        const auto ficha = ficha_de(cursor, origen);
        if (!protocolo::es_ficha_anotada_aceptable(ficha, protocolo::ReglasDeEnlace{})) {
          break;
        }
        const auto eleccion = elegir_camino(ficha, origen, m.donde);
        if (eleccion.negativa) {
          break;
        }
        protocolo::DirectorioAnotar pedido;
        pedido.ficha = ficha;
        m.conocidas.insert(huella);
        m.libro.anotar(pedido, huella, origen, 12, eleccion, m.ahora);
        break;
      }
      case 1:
        m.libro.comprobada(huella, cursor.u8() & 1, m.ahora);
        break;
      case 2:
        m.libro.vencer(m.ahora);
        break;
      case 3:
        m.libro.dar_de_baja(huella);
        break;
      case 4:
        m.libro.foto(m.ahora, m.ms_de_pared);
        break;
      default:
        m.libro.por_comprobar(m.ahora, 1 + cursor.u8() % 8);
        break;
    }
    revisar(m, nullptr);
  }
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t tamano) {
  if (tamano == 0) {
    return 0;
  }
  Cursor cursor(gsl::span<const std::uint8_t>(datos, tamano));
  Montaje montaje;
  switch (cursor.u8() % 3) {
    case 0:
      modo_marcos(montaje, cursor);
      break;
    case 1:
      modo_anotacion(montaje, cursor);
      break;
    default:
      modo_libro(montaje, cursor);
      break;
  }
  return 0;
}

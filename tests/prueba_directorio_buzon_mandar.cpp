#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/textos.h"
#include "common/version.h"
#include "directorio_fichas_de_prueba.h"
#include "directorio_mensajes_de_prueba.h"
#include "directory/base_directorio.h"
#include "directory/buzon.h"
#include "directory/consultas_directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using directorio_de_prueba::cuerpo_de;
using directorio_de_prueba::huella_de;
using directorio_de_prueba::ip;
using std::chrono::seconds;

namespace {
constexpr std::uint64_t kMs = 1700000000000ULL;
constexpr std::uint64_t kMsRedondeado = 1699999200000ULL;
constexpr const char* kOrigen = "203.0.113.9:50000";

struct Montaje {
  OpcionesDirectorio opciones;
  Instante arranque = Reloj::now();
  Instante ahora = arranque + seconds(400);
  Huella huella = huella_de(1);
  DondeEstoy donde;
  Libro libro{opciones, arranque};
  TopesDeLista listas{opciones, arranque};
  TopesDeConsultas consultas{opciones};
  relay::PruebasDePuerto pruebas{opciones.pruebas, arranque};
  std::unique_ptr<BaseDirectorio> base = BaseDirectorio::abrir(L"");
  std::vector<std::string> registrado;
  RegistroDelDirectorio registro{elegir_idioma("es"), [this](const std::string& linea) { registrado.push_back(linea); }};
  servidor::Proteccion proteccion{opciones.proteccion};
  Buzon buzon{opciones};
  ContextoDirectorio contexto{opciones, huella, libro, listas, consultas, pruebas, base.get(), registro, proteccion, donde, kMs, false, &buzon};
};

std::vector<protocolo::Marco> marcos_de(const ConsultaDirectorio& consulta) {
  protocolo::Ensamblador ensamblador;
  gsl::span<const std::uint8_t> datos = consulta.conexion.por_enviar();
  std::vector<protocolo::Marco> marcos;
  while (!datos.empty()) {
    auto marco = ensamblador.siguiente(datos);
    if (!marco) {
      break;
    }
    marcos.push_back(*marco);
  }
  return marcos;
}

std::uint16_t numero(protocolo::TipoMensaje tipo) {
  return static_cast<std::uint16_t>(tipo);
}

protocolo::Marco marco_de(protocolo::TipoMensaje tipo, const std::vector<std::uint8_t>& cuerpo) {
  protocolo::Marco marco;
  marco.tipo = numero(tipo);
  marco.cuerpo = cuerpo;
  return marco;
}

void saludada_desde(ConsultaDirectorio& consulta) {
  consulta.saludada = true;
  consulta.version = 12;
  for (std::size_t i = 0; i < consulta.desafio.size(); ++i) {
    consulta.desafio[i] = static_cast<std::uint8_t>(0x40 + i);
  }
}

std::optional<protocolo::DirectorioNegado> negado_de(const ConsultaDirectorio& consulta) {
  const auto marcos = marcos_de(consulta);
  if (marcos.size() != 1 || marcos[0].tipo != numero(protocolo::TipoMensaje::directorio_negado)) {
    return std::nullopt;
  }
  return protocolo::leer_mensaje<protocolo::DirectorioNegado>(marcos[0].cuerpo);
}

std::optional<std::uint32_t> recibido_de(const ConsultaDirectorio& consulta) {
  const auto marcos = marcos_de(consulta);
  if (marcos.size() != 1 || marcos[0].tipo != numero(protocolo::TipoMensaje::directorio_reporte_recibido)) {
    return std::nullopt;
  }
  const auto mensaje = protocolo::leer_mensaje<protocolo::DirectorioReporteRecibido>(marcos[0].cuerpo);
  if (!mensaje) {
    return std::nullopt;
  }
  return mensaje->numero;
}

std::optional<protocolo::DirectorioEstadoDeReportes> estados_de(const ConsultaDirectorio& consulta) {
  const auto marcos = marcos_de(consulta);
  if (marcos.size() != 1 || marcos[0].tipo != numero(protocolo::TipoMensaje::directorio_estado_de_reportes)) {
    return std::nullopt;
  }
  return protocolo::leer_mensaje<protocolo::DirectorioEstadoDeReportes>(marcos[0].cuerpo);
}

protocolo::DirectorioMandarReporte reporte_de(std::uint8_t semilla, const std::string& texto = "Se cierra al abrir la sala") {
  protocolo::DirectorioMandarReporte reporte;
  for (std::size_t i = 0; i < reporte.secreto.size(); ++i) {
    reporte.secreto[i] = static_cast<std::uint8_t>(semilla + i);
  }
  reporte.tipo = protocolo::TipoDeReporte::algo_anda_mal;
  reporte.texto = texto;
  return reporte;
}

std::unique_ptr<ConsultaDirectorio> enviar(Montaje& montaje, const protocolo::DirectorioMandarReporte& reporte,
                                           const char* origen = kOrigen, std::uint64_t dificultad = 0,
                                           std::uint64_t prueba = 0) {
  auto consulta = std::make_unique<ConsultaDirectorio>(1, ip(origen));
  saludada_desde(*consulta);
  consulta->dificultad = static_cast<std::uint8_t>(dificultad);
  auto mensaje = reporte;
  mensaje.prueba_de_trabajo = prueba;
  mandar_reporte(*consulta, marco_de(protocolo::TipoMensaje::directorio_mandar_reporte, cuerpo_de(mensaje)),
                 montaje.contexto, montaje.ahora);
  return consulta;
}

std::unique_ptr<ConsultaDirectorio> consultar(Montaje& montaje, const std::vector<SecretoDeReporte>& secretos,
                                              const char* origen = kOrigen) {
  auto consulta = std::make_unique<ConsultaDirectorio>(1, ip(origen));
  saludada_desde(*consulta);
  protocolo::DirectorioConsultarReportes pedido;
  pedido.secretos = secretos;
  consultar_reportes(*consulta, marco_de(protocolo::TipoMensaje::directorio_consultar_reportes, cuerpo_de(pedido)),
                     montaje.contexto, montaje.ahora);
  return consulta;
}

bool aparece_en_el_registro(const Montaje& montaje, const std::string& texto) {
  for (const auto& linea : montaje.registrado) {
    if (linea.find(texto) != std::string::npos) {
      return true;
    }
  }
  return false;
}
}

TEST_CASE("ReporteGuardadoDevuelveNumero") {
  Montaje montaje;
  const auto consulta = enviar(montaje, reporte_de(1));
  const auto recibido = recibido_de(*consulta);
  REQUIRE(recibido.has_value());
  CHECK(*recibido == 1);
  CHECK(consulta->conexion.despedida());
  CHECK_FALSE(consulta->conexion.cortada());
  const auto fila = montaje.base->reporte(1);
  REQUIRE(fila.has_value());
  CHECK(fila->reporte.texto == "Se cierra al abrir la sala");
  CHECK(fila->estado == static_cast<std::uint8_t>(protocolo::EstadoDeReporte::nuevo));
  CHECK(montaje.buzon.soltar_recibidos() == 1);
  CHECK(montaje.buzon.soltar_recibidos() == 0);
  const auto segundo = enviar(montaje, reporte_de(2));
  CHECK(recibido_de(*segundo) == std::optional<std::uint32_t>(2));
}

TEST_CASE("RepetidoNoGastaTope") {
  Montaje montaje;
  for (int vez = 0; vez < 10; ++vez) {
    const auto consulta = enviar(montaje, reporte_de(1));
    CHECK(recibido_de(*consulta) == std::optional<std::uint32_t>(1));
  }
  CHECK(montaje.buzon.soltar_recibidos() == 1);
  for (std::uint8_t semilla = 2; semilla <= 5; ++semilla) {
    const auto consulta = enviar(montaje, reporte_de(semilla));
    CHECK(recibido_de(*consulta).has_value());
  }
  const auto de_mas = enviar(montaje, reporte_de(6));
  const auto negado = negado_de(*de_mas);
  REQUIRE(negado.has_value());
  CHECK(negado->pedido == protocolo::TipoMensaje::directorio_mandar_reporte);
  CHECK(negado->motivo == protocolo::MotivoDirectorio::demasiado_rapido);
  CHECK(negado->segundos_de_espera > 0);
  CHECK_FALSE(montaje.base->reporte(6).has_value());
}

TEST_CASE("PruebaDeTrabajoMalaNoGuarda") {
  Montaje montaje;
  ConsultaDirectorio medida(1, ip(kOrigen));
  saludada_desde(medida);
  std::uint64_t mala = 0;
  while (protocolo::prueba_de_trabajo_valida(medida.desafio, montaje.huella, mala, 4)) {
    ++mala;
  }
  for (int vez = 0; vez < 8; ++vez) {
    const auto consulta = enviar(montaje, reporte_de(static_cast<std::uint8_t>(vez + 1)), kOrigen, 4, mala);
    const auto negado = negado_de(*consulta);
    REQUIRE(negado.has_value());
    CHECK(negado->motivo == protocolo::MotivoDirectorio::prueba_de_trabajo);
  }
  CHECK(montaje.registro.veces(EventoDirectorio::prueba_de_trabajo_mala) == 8);
  CHECK(montaje.base->reportes_abiertos() == 0);
  std::uint64_t buena = 0;
  while (!protocolo::prueba_de_trabajo_valida(medida.desafio, montaje.huella, buena, 4)) {
    ++buena;
  }
  const auto aceptado = enviar(montaje, reporte_de(1), kOrigen, 4, buena);
  CHECK(recibido_de(*aceptado) == std::optional<std::uint32_t>(1));
}

TEST_CASE("BuzonLlenoDiceLleno") {
  Montaje montaje;
  ReporteDelBuzon lleno;
  lleno.secreto[0] = 0xEE;
  lleno.tipo = 1;
  lleno.recibido = kMsRedondeado;
  lleno.texto = "ocupa todo el lugar";
  lleno.tamano = kMaximoBytesDeReportes;
  REQUIRE(montaje.base->guardar_reporte(lleno).como == AlGuardar::guardado);
  const auto consulta = enviar(montaje, reporte_de(1));
  const auto negado = negado_de(*consulta);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::buzon_lleno);
  CHECK(negado->segundos_de_espera == kSegundosBuzonLleno);
  CHECK(montaje.registro.veces(EventoDirectorio::buzon_lleno) == 1);
  CHECK(montaje.buzon.soltar_recibidos() == 0);
  CHECK_FALSE(aparece_en_el_registro(montaje, "203.0.113"));
  CHECK_FALSE(aparece_en_el_registro(montaje, "Se cierra"));
}

TEST_CASE("ErrorDeBaseEsNoPermitido") {
  Montaje montaje;
  montaje.contexto.base = nullptr;
  const auto sin_base = enviar(montaje, reporte_de(1));
  const auto negado = negado_de(*sin_base);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::no_permitido);
  CHECK(negado->segundos_de_espera == 0);
  CHECK(montaje.buzon.soltar_recibidos() == 0);

  Montaje otro;
  otro.contexto.buzon = nullptr;
  const auto sin_buzon = enviar(otro, reporte_de(1));
  const auto negado_sin_buzon = negado_de(*sin_buzon);
  REQUIRE(negado_sin_buzon.has_value());
  CHECK(negado_sin_buzon->motivo == protocolo::MotivoDirectorio::no_permitido);
  CHECK_FALSE(otro.base->reporte(1).has_value());
}

TEST_CASE("ConsultaSinSecretosConocidosEsNoEsta") {
  Montaje montaje;
  const auto consulta = consultar(montaje, {reporte_de(1).secreto});
  const auto negado = negado_de(*consulta);
  REQUIRE(negado.has_value());
  CHECK(negado->pedido == protocolo::TipoMensaje::directorio_consultar_reportes);
  CHECK(negado->motivo == protocolo::MotivoDirectorio::no_esta);
  CHECK(consulta->conexion.despedida());

  for (int vez = 0; vez < 40; ++vez) {
    const auto repetida = consultar(montaje, {reporte_de(1).secreto});
    if (vez >= 29) {
      const auto de_mas = negado_de(*repetida);
      REQUIRE(de_mas.has_value());
      CHECK(de_mas->motivo == protocolo::MotivoDirectorio::demasiado_rapido);
    }
  }
}

TEST_CASE("ConsultaDevuelveEstados") {
  Montaje montaje;
  REQUIRE(recibido_de(*enviar(montaje, reporte_de(1))).has_value());
  REQUIRE(recibido_de(*enviar(montaje, reporte_de(2))).has_value());
  CHECK(montaje.base->marcar_reportes(2, 2, protocolo::EstadoDeReporte::visto, kMs) == 1);
  const auto consulta = consultar(montaje, {reporte_de(2).secreto, reporte_de(9).secreto, reporte_de(1).secreto});
  const auto estados = estados_de(*consulta);
  REQUIRE(estados.has_value());
  REQUIRE(estados->reportes.size() == 2);
  CHECK(estados->reportes[0].numero == 2);
  CHECK(estados->reportes[0].estado == protocolo::EstadoDeReporte::visto);
  CHECK(estados->reportes[1].numero == 1);
  CHECK(estados->reportes[1].estado == protocolo::EstadoDeReporte::nuevo);
  CHECK(consulta->conexion.despedida());
}

TEST_CASE("LaIpNoLlegaALaBase") {
  Montaje montaje;
  protocolo::DirectorioMandarReporte reporte = reporte_de(1, "no anda el microfono");
  reporte.contacto = "alguien@correo.example";
  protocolo::DatosTecnicos datos;
  datos.version = kVersionPrograma;
  datos.compilacion = protocolo::Compilacion::clasica;
  datos.windows = "Windows XP SP3";
  datos.procesador = "Atom N270";
  datos.memoria_mb = 1024;
  datos.registro = "linea uno\nlinea dos";
  reporte.datos = datos;
  REQUIRE(recibido_de(*enviar(montaje, reporte, "203.0.113.77:41000")).has_value());
  const auto fila = montaje.base->reporte(1);
  REQUIRE(fila.has_value());
  CHECK(fila->reporte.compilacion == static_cast<std::uint8_t>(protocolo::Compilacion::clasica));
  CHECK(fila->reporte.contacto == "alguien@correo.example");
  CHECK(fila->reporte.tecnicos == "Windows XP SP3\nAtom N270\n1024\nlinea uno\nlinea dos");
  CHECK(fila->reporte.version == a_texto(kVersionPrograma));
  for (const std::string* campo :
       {&fila->reporte.version, &fila->reporte.texto, &fila->reporte.tecnicos, &fila->reporte.contacto}) {
    CHECK(campo->find("203.0.113") == std::string::npos);
    CHECK(campo->find("41000") == std::string::npos);
  }
  CHECK(fila->reporte.tamano > 0);
}

TEST_CASE("ElReporteNoVaAlRegistro") {
  Montaje montaje;
  protocolo::DirectorioMandarReporte reporte = reporte_de(1, "texto secreto del reporte");
  reporte.contacto = "contacto@correo.example";
  REQUIRE(recibido_de(*enviar(montaje, reporte, "203.0.113.55:40000")).has_value());
  for (std::uint8_t semilla = 2; semilla <= 7; ++semilla) {
    enviar(montaje, reporte_de(semilla, "texto secreto del reporte"), "203.0.113.55:40000");
  }
  CHECK_FALSE(aparece_en_el_registro(montaje, "texto secreto"));
  CHECK_FALSE(aparece_en_el_registro(montaje, "contacto@correo"));
  CHECK_FALSE(aparece_en_el_registro(montaje, "203.0.113.55"));
  CHECK_FALSE(aparece_en_el_registro(montaje, "0001"));
}

TEST_CASE("RecibidoRedondeadoALaHora") {
  Montaje montaje;
  REQUIRE(recibido_de(*enviar(montaje, reporte_de(1))).has_value());
  const auto fila = montaje.base->reporte(1);
  REQUIRE(fila.has_value());
  CHECK(fila->reporte.recibido == kMsRedondeado);
  CHECK(fila->reporte.recibido % 3600000 == 0);
  CHECK(fila->cambiado == fila->reporte.recibido);
  CHECK(fila->reporte.recibido != kMs);
}

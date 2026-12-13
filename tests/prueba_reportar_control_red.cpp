#include <ostream>
#include <chrono>
#include <string>
#include <thread>

#include "reportar_de_prueba.h"

namespace rp = reportar_de_prueba;
using ventrik::cliente::ComoSeCerro;
using ventrik::cliente::EstadoLocalDeReporte;
using ventrik::cliente::ReporteGuardado;
using ventrik::protocolo::EstadoDeReporte;

namespace {
bool ofrece_con(const std::wstring& carpeta) {
  ventrik::ui::Reportar reportar(carpeta, [] {});
  const bool ofrece = reportar.ofrecer();
  reportar.parar();
  return ofrece;
}
}

TEST_CASE("OfertaTrasCierreSinDespedirse") {
  for (const ComoSeCerro como : {ComoSeCerro::sin_despedirse, ComoSeCerro::por_error}) {
    const std::wstring carpeta = rp::carpeta_nueva(L"oferta");
    rp::poner_cierre(carpeta, como, como == ComoSeCerro::por_error ? 0xC0000005u : 0u);
    {
      ventrik::ui::Reportar reportar(carpeta, [] {});
      CHECK(reportar.ofrecer());
      CHECK_FALSE(reportar.abierta());
      reportar.olvidar_el_cierre();
      CHECK_FALSE(reportar.ofrecer());
      reportar.abrir(ventrik::elegir_idioma("en"), true, {});
      CHECK(reportar.abierta());
      CHECK_FALSE(reportar.ofrecer());
      CHECK(reportar.pantalla().despues_de_un_cierre);
      CHECK(reportar.pantalla().tipo == ventrik::protocolo::TipoDeReporte::algo_anda_mal);
      reportar.parar();
    }
    rp::limpiar(carpeta);
  }
}

TEST_CASE("SinOfertaTrasCierreBien") {
  const std::wstring carpeta = rp::carpeta_nueva(L"sinoferta");
  CHECK_FALSE(ofrece_con(carpeta));

  rp::poner_cierre(carpeta, ComoSeCerro::bien);
  CHECK_FALSE(ofrece_con(carpeta));

  rp::escribir_archivo(carpeta + L"\\cierre.dat", {1, 2, 3});
  CHECK_FALSE(ofrece_con(carpeta));

  rp::poner_cierre(carpeta, ComoSeCerro::bien);
  {
    ventrik::ui::Reportar reportar(carpeta, [] {});
    CHECK_FALSE(reportar.ofrecer());
    reportar.abrir(ventrik::elegir_idioma("es"), false, {});
    CHECK_FALSE(reportar.pantalla().despues_de_un_cierre);
    reportar.parar();
  }
  rp::limpiar(carpeta);
}

TEST_CASE("CerrarBienAntesDeParar") {
  const std::wstring carpeta = rp::carpeta_nueva(L"cerrar");
  {
    ventrik::ui::Reportar reportar(carpeta, [] {});
    const auto al_arrancar = rp::leer_cierre(carpeta);
    REQUIRE(al_arrancar.has_value());
    CHECK(al_arrancar->como == ComoSeCerro::sin_despedirse);

    const auto desde = std::chrono::steady_clock::now();
    reportar.cerrar_bien();
    const auto tardo = std::chrono::steady_clock::now() - desde;
    CHECK(tardo < std::chrono::seconds(2));

    const auto despues = rp::leer_cierre(carpeta);
    REQUIRE(despues.has_value());
    CHECK(despues->como == ComoSeCerro::bien);
    reportar.parar();
  }
  const auto al_final = rp::leer_cierre(carpeta);
  REQUIRE(al_final.has_value());
  CHECK(al_final->como == ComoSeCerro::bien);
  CHECK_FALSE(ofrece_con(carpeta));
  rp::limpiar(carpeta);
}

TEST_CASE("PendienteSaleSoloAlVolverElBuzon") {
  const std::wstring carpeta = rp::carpeta_nueva(L"pendiente");
  {
    ventrik::ui::Reportar reportar(carpeta, [] {});
    reportar.abrir(ventrik::elegir_idioma("es"), false, {});
    rp::SinVentana sin_ventana(1.0f, ImVec2(rp::kAnchoGrande, rp::kAltoGrande));
    REQUIRE(rp::enviar_uno(reportar, sin_ventana, carpeta));

    const auto guardados = ventrik::cliente::cargar_reportes(carpeta);
    REQUIRE(guardados.size() == 1);
    CHECK(guardados[0].estado == EstadoLocalDeReporte::pendiente);
    CHECK(guardados[0].secreto != decltype(guardados[0].secreto){});
    CHECK(reportar.pantalla().que_paso[0] == '\0');

    for (int i = 0; i < 50; ++i) {
      reportar.atender(true);
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const auto despues = ventrik::cliente::cargar_reportes(carpeta);
    REQUIRE(despues.size() == 1);
    CHECK(despues[0].estado == EstadoLocalDeReporte::pendiente);
    CHECK(despues[0].intentos <= 1);
    reportar.parar();
  }
  {
    ventrik::ui::Reportar otra_vez(carpeta, [] {});
    for (int i = 0; i < 10; ++i) {
      otra_vez.atender(true);
    }
    const auto sigue = ventrik::cliente::cargar_reportes(carpeta);
    REQUIRE(sigue.size() == 1);
    CHECK(sigue[0].estado == EstadoLocalDeReporte::pendiente);
    otra_vez.parar();
  }
  rp::limpiar(carpeta);
}

TEST_CASE("ResueltoSeVeEnMisReportes") {
  const std::wstring carpeta = rp::carpeta_nueva(L"resuelto");
  ReporteGuardado enviado;
  enviado.estado = EstadoLocalDeReporte::enviado;
  enviado.secreto.fill(7);
  enviado.creado_ms = 1767225600000ull;
  enviado.intentos = 1;
  enviado.numero = 42;
  enviado.ultimo_estado = EstadoDeReporte::resuelto;
  REQUIRE(ventrik::cliente::guardar_reportes(carpeta, {enviado}));
  {
    ventrik::ui::Reportar reportar(carpeta, [] {});
    reportar.abrir(ventrik::elegir_idioma("es"), false, {});
    rp::SinVentana sin_ventana(1.0f, ImVec2(rp::kAnchoGrande, rp::kAltoGrande));
    bool en_mios = false;
    for (float y = 4; y < 50 && !en_mios; y += 6) {
      for (float x = 1280; x > 1000 && !en_mios; x -= 12) {
        rp::tocar(reportar, sin_ventana, ImVec2(x, y));
        en_mios = reportar.pantalla().vista == ventrik::ui::VistaDeReportar::mios;
      }
    }
    REQUIRE(en_mios);
    REQUIRE(reportar.pantalla().mios.size() == 1);
    CHECK(reportar.pantalla().mios[0].numero == 42);
    CHECK(reportar.pantalla().mios[0].ultimo_estado == EstadoDeReporte::resuelto);

    for (int i = 0; i < 200 && reportar.pantalla().consultando; ++i) {
      reportar.atender(true);
      rp::cuadro(reportar, sin_ventana, ImVec2(5, rp::kAltoGrande - 5));
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    CHECK_FALSE(reportar.pantalla().consultando);
    REQUIRE(reportar.pantalla().mios.size() == 1);
    CHECK(reportar.pantalla().mios[0].ultimo_estado == EstadoDeReporte::resuelto);
    reportar.parar();
  }
  const auto en_disco = ventrik::cliente::cargar_reportes(carpeta);
  REQUIRE(en_disco.size() == 1);
  CHECK(en_disco[0].ultimo_estado == EstadoDeReporte::resuelto);
  rp::limpiar(carpeta);
}

#include <ostream>
#include <chrono>
#include <string>

#include "reportar_de_prueba.h"

namespace rp = reportar_de_prueba;
using ventrik::cliente::ComoSeCerro;

TEST_CASE("NadaSeEnviaSinApretarEnviar") {
  const std::wstring carpeta = rp::carpeta_nueva(L"nada");
  rp::poner_cierre(carpeta, ComoSeCerro::sin_despedirse);
  {
    ventrik::ui::Reportar reportar(carpeta, [] {});
    CHECK(reportar.ofrecer());
    CHECK_FALSE(reportar.abierta());
    for (int i = 0; i < 10; ++i) {
      CHECK_FALSE(reportar.atender(true));
    }
    CHECK_FALSE(rp::existe(carpeta + L"\\reportes.dat"));

    reportar.abrir(ventrik::elegir_idioma("es"), true, {});
    CHECK(reportar.abierta());
    CHECK_FALSE(reportar.ofrecer());
    CHECK(reportar.pantalla().despues_de_un_cierre);
    CHECK(reportar.pantalla().aviso.empty());

    rp::SinVentana sin_ventana(1.0f, ImVec2(rp::kAnchoGrande, rp::kAltoGrande));
    for (int i = 0; i < 100; ++i) {
      rp::cuadro(reportar, sin_ventana, ImVec2(20, 20));
      reportar.atender(true);
    }
    CHECK_FALSE(rp::existe(carpeta + L"\\reportes.dat"));
    CHECK(reportar.pantalla().aviso.empty());
    CHECK(ventrik::cliente::cargar_reportes(carpeta).empty());
    reportar.cerrar_bien();
    reportar.parar();
  }
  rp::limpiar(carpeta);
}

TEST_CASE("ReportarCuadroLiviano") {
  const std::wstring carpeta = rp::carpeta_nueva(L"liviano");
  {
    ventrik::ui::Reportar reportar(carpeta, [] {});
    reportar.abrir(ventrik::elegir_idioma("es"), false, {});
    rp::SinVentana sin_ventana(1.0f, ImVec2(rp::kAnchoGrande, rp::kAltoGrande));
    float donde = 0;
    for (float y = 60; y < rp::kAltoGrande - 10 && donde == 0; y += 6) {
      rp::tocar(reportar, sin_ventana, ImVec2(300, y));
      if (sin_ventana.escribiendo()) {
        donde = y;
      }
    }
    REQUIRE(donde > 0);
    rp::cuadro(reportar, sin_ventana, ImVec2(300, donde), false, "se corta la voz");
    for (float y = donde + 6; y < rp::kAltoGrande - 10 && !reportar.pantalla().ver_previa; y += 6) {
      rp::tocar(reportar, sin_ventana, ImVec2(300, y));
    }
    CHECK(reportar.pantalla().ver_previa);
    CHECK_FALSE(reportar.pantalla().previa.empty());
    CHECK_FALSE(rp::existe(carpeta + L"\\reportes.dat"));

    constexpr int kCuadros = 100;
    const auto desde = std::chrono::steady_clock::now();
    for (int i = 0; i < kCuadros; ++i) {
      rp::cuadro(reportar, sin_ventana, ImVec2(5, rp::kAltoGrande - 5));
    }
    const auto total = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - desde);
    MESSAGE("reportar: " << total.count() / kCuadros << " ms por cuadro con la vista previa abierta");
    CHECK(total.count() / kCuadros < 30);
    CHECK(reportar.pantalla().ver_previa);
    reportar.parar();
  }
  rp::limpiar(carpeta);
}

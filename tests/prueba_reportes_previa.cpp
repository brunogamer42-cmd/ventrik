#include <ostream>
#include <cstdint>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "client/reportes.h"
#include "common/protocol/pedidos.h"
#include "common/textos.h"
#include "common/version.h"

using ventrik::Clave;
using ventrik::cliente::texto_para_github;
using ventrik::cliente::vista_previa;
using ventrik::protocolo::Compilacion;
using ventrik::protocolo::DatosTecnicos;
using ventrik::protocolo::DirectorioMandarReporte;
using ventrik::protocolo::TipoDeReporte;

namespace {
DirectorioMandarReporte reporte_de_prueba() {
  DirectorioMandarReporte reporte;
  reporte.tipo = TipoDeReporte::algo_anda_mal;
  reporte.despues_de_un_cierre = true;
  reporte.texto = "Se corta la voz al hablar";
  reporte.contacto = "yo@example.com";
  DatosTecnicos datos;
  datos.version = ventrik::VersionPrograma{1, 2, 3};
  datos.compilacion = Compilacion::clasica;
  datos.windows = "5.1.2600 SP3 32 bits";
  datos.procesador = "Procesador de prueba";
  datos.memoria_mb = 2048;
  datos.registro = "2026-11-30 14:05  Ventrik arranco.\n2026-11-30 14:06  Cierre.";
  reporte.datos = datos;
  return reporte;
}

std::string texto_de(ventrik::Idioma idioma, Clave clave) { return std::string(ventrik::texto(idioma, clave)); }

bool tiene(const std::string& texto, const std::string& buscado) { return texto.find(buscado) != std::string::npos; }

std::string previa_leida(const DirectorioMandarReporte& reporte, ventrik::Idioma idioma) {
  ventrik::protocolo::Escritor escritor;
  escribir(escritor, reporte);
  if (!escritor.ok()) {
    return std::string();
  }
  const auto leido = ventrik::protocolo::leer_mensaje<DirectorioMandarReporte>(escritor.datos());
  return leido.has_value() ? vista_previa(*leido, idioma) : std::string();
}
}  // namespace

TEST_CASE("LoQueSeEnviaEsLoQueSeMuestra") {
  const auto es = ventrik::elegir_idioma("es");
  const DirectorioMandarReporte reporte = reporte_de_prueba();
  const std::string previa = vista_previa(reporte, es);
  CHECK(tiene(previa, texto_de(es, Clave::reportar_algo_anda_mal)));
  CHECK(tiene(previa, "1.2.3"));
  CHECK(tiene(previa, texto_de(es, Clave::reportar_previa_clasica)));
  CHECK_FALSE(tiene(previa, texto_de(es, Clave::reportar_previa_moderna)));
  CHECK(tiene(previa, texto_de(es, Clave::reportar_previa_cierre)));
  CHECK(tiene(previa, "5.1.2600 SP3 32 bits"));
  CHECK(tiene(previa, "Procesador de prueba"));
  CHECK(tiene(previa, "2048"));
  CHECK(tiene(previa, reporte.datos->registro));
  CHECK(tiene(previa, reporte.texto));
  CHECK(tiene(previa, reporte.contacto));
  CHECK(previa.back() != '\n');
  CHECK(previa_leida(reporte, es) == previa);

  const auto cambia = [&](DirectorioMandarReporte otro) { return vista_previa(otro, es) != previa; };
  DirectorioMandarReporte tipo = reporte;
  tipo.tipo = TipoDeReporte::tengo_una_idea;
  CHECK(cambia(tipo));
  DirectorioMandarReporte version = reporte;
  version.datos->version.parche = 4;
  CHECK(cambia(version));
  DirectorioMandarReporte compilacion = reporte;
  compilacion.datos->compilacion = Compilacion::moderna;
  CHECK(cambia(compilacion));
  DirectorioMandarReporte cierre = reporte;
  cierre.despues_de_un_cierre = false;
  CHECK(cambia(cierre));
  DirectorioMandarReporte windows = reporte;
  windows.datos->windows = "10.0.19045 64 bits";
  CHECK(cambia(windows));
  DirectorioMandarReporte procesador = reporte;
  procesador.datos->procesador = "Otro procesador";
  CHECK(cambia(procesador));
  DirectorioMandarReporte memoria = reporte;
  memoria.datos->memoria_mb = 4096;
  CHECK(cambia(memoria));
  DirectorioMandarReporte registro = reporte;
  registro.datos->registro = "2026-11-30 14:05  Ventrik arranco.";
  CHECK(cambia(registro));
  DirectorioMandarReporte texto = reporte;
  texto.texto = "Otro texto";
  CHECK(cambia(texto));
  DirectorioMandarReporte contacto = reporte;
  contacto.contacto = "otro@example.com";
  CHECK(cambia(contacto));
  DirectorioMandarReporte sin_datos = reporte;
  sin_datos.datos.reset();
  CHECK(cambia(sin_datos));
  CHECK(tiene(vista_previa(sin_datos, es), texto_de(es, Clave::reportar_previa_sin_datos)));
  CHECK_FALSE(tiene(vista_previa(sin_datos, es), texto_de(es, Clave::reportar_previa_windows)));
}

TEST_CASE("GithubSinContacto") {
  const auto es = ventrik::elegir_idioma("es");
  const DirectorioMandarReporte reporte = reporte_de_prueba();
  const std::string github = texto_para_github(reporte, es);
  CHECK(github.rfind("## ", 0) == 0);
  CHECK(github.rfind("## " + ventrik::con_datos(texto_de(es, Clave::reportar_github_titulo), {"1.2.3"}) + "\n\n", 0) == 0);
  CHECK_FALSE(tiene(github, reporte.contacto));
  CHECK_FALSE(tiene(github, texto_de(es, Clave::reportar_previa_contacto)));
  CHECK(tiene(github, reporte.texto));
  CHECK(tiene(github, reporte.datos->registro));
  CHECK(tiene(github, "5.1.2600 SP3 32 bits"));
  CHECK(tiene(vista_previa(reporte, es), reporte.contacto));

  DirectorioMandarReporte sin_datos = reporte;
  sin_datos.datos.reset();
  const std::string sin = texto_para_github(sin_datos, es);
  CHECK(sin.rfind("## " + ventrik::con_datos(texto_de(es, Clave::reportar_github_titulo),
                                             {ventrik::a_texto(ventrik::kVersionPrograma)}) + "\n\n", 0) == 0);
  CHECK_FALSE(tiene(sin, reporte.contacto));
}

#include "client/reportes.h"

#include "common/version.h"
#include "common/textos.h"

#include <string>
#include <vector>

namespace ventrik::cliente {

namespace {

std::string unir_lineas(const std::vector<std::string>& lineas) {
  std::string resultado;
  for (const std::string& linea : lineas) {
    if (!resultado.empty()) {
      resultado += '\n';
    }
    resultado += linea;
  }
  return resultado;
}

std::string armar(const protocolo::DirectorioMandarReporte& reporte, Idioma idioma, bool con_contacto) {
  std::vector<std::string> lineas;

  const std::string tipo =
      reporte.tipo == protocolo::TipoDeReporte::algo_anda_mal
          ? std::string(texto(idioma, Clave::reportar_algo_anda_mal))
          : std::string(texto(idioma, Clave::reportar_tengo_una_idea));
  lineas.push_back(std::string(texto(idioma, Clave::reportar_previa_tipo)) + " " + tipo);

  if (reporte.datos.has_value()) {
    const protocolo::DatosTecnicos& datos = *reporte.datos;
    const std::string compilacion =
        datos.compilacion == protocolo::Compilacion::moderna
            ? std::string(texto(idioma, Clave::reportar_previa_moderna))
            : std::string(texto(idioma, Clave::reportar_previa_clasica));
    lineas.push_back(std::string(texto(idioma, Clave::reportar_previa_version)) + " " +
                     a_texto(datos.version) + " (" + compilacion + ")");
  }

  if (reporte.despues_de_un_cierre) {
    lineas.push_back(std::string(texto(idioma, Clave::reportar_previa_cierre)));
  }

  if (reporte.datos.has_value()) {
    const protocolo::DatosTecnicos& datos = *reporte.datos;
    lineas.push_back(std::string(texto(idioma, Clave::reportar_previa_windows)) + " " + datos.windows);
    lineas.push_back(std::string(texto(idioma, Clave::reportar_previa_procesador)) + " " + datos.procesador);
    lineas.push_back(con_datos(texto(idioma, Clave::reportar_previa_memoria), {std::to_string(datos.memoria_mb)}));
  } else {
    lineas.push_back(std::string(texto(idioma, Clave::reportar_previa_sin_datos)));
  }

  if (con_contacto && !reporte.contacto.empty()) {
    lineas.push_back(std::string(texto(idioma, Clave::reportar_previa_contacto)) + " " + reporte.contacto);
  }

  lineas.push_back(std::string());
  lineas.push_back(reporte.texto);

  if (reporte.datos.has_value() && !reporte.datos->registro.empty()) {
    lineas.push_back(std::string());
    lineas.push_back(std::string(texto(idioma, Clave::reportar_previa_registro)));
    lineas.push_back(reporte.datos->registro);
  }

  return unir_lineas(lineas);
}

}

std::string vista_previa(const protocolo::DirectorioMandarReporte& reporte, Idioma idioma) {
  return armar(reporte, idioma, true);
}

std::string texto_para_github(const protocolo::DirectorioMandarReporte& reporte, Idioma idioma) {
  const std::string version =
      reporte.datos.has_value() ? a_texto(reporte.datos->version) : a_texto(kVersionPrograma);
  const std::string titulo =
      "## " + con_datos(texto(idioma, Clave::reportar_github_titulo), {version}) + "\n\n";
  return titulo + armar(reporte, idioma, false);
}

}

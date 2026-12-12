#include "client/busqueda_publica.h"

#include "common/plegado.h"

#include <algorithm>
#include <string>

namespace ventrik::cliente {

std::vector<Pais> leer_paises(std::string_view lista) {
  std::vector<Pais> paises;
  std::size_t desde = 0;
  while (desde <= lista.size() && paises.size() < 64) {
    const std::size_t barra = lista.find('|', desde);
    const std::size_t hasta = barra == std::string_view::npos ? lista.size() : barra;
    const std::string_view trozo = lista.substr(desde, hasta - desde);
    if (trozo.size() >= 4 && trozo.size() <= 67 && trozo[0] >= 'A' && trozo[0] <= 'Z' &&
        trozo[1] >= 'A' && trozo[1] <= 'Z' && trozo[2] == ' ') {
      paises.push_back(Pais{std::string(trozo.data(), 2), std::string(trozo.data() + 3, trozo.size() - 3)});
    }
    if (barra == std::string_view::npos) break;
    desde = barra + 1;
  }
  return paises;
}

std::vector<FichaBuscable> preparar(const std::vector<protocolo::FichaPublica>& fichas,
                                   const std::vector<Pais>& paises) {
  std::vector<FichaBuscable> buscables;
  buscables.reserve(fichas.size());
  for (const auto& ficha : fichas) {
    const Plegado plegado = plegar(ficha.ficha.nombre);
    FichaBuscable buscable;
    buscable.nombre = plegado.busqueda;
    if (!es_nombre_de_fabrica(ficha.ficha.nombre)) buscable.forma = plegado.forma;
    std::string nombre_del_pais;
    for (const auto& pais : paises) {
      if (pais.codigo == ficha.ficha.pais) {
        nombre_del_pais = pais.nombre;
        break;
      }
    }
    std::string otros = ficha.ficha.ciudad + " " + ficha.ficha.pais + " " + nombre_del_pais + " ";
    if (ficha.directo) otros += red::a_texto(*ficha.directo);
    buscable.otros = plegar(otros).busqueda;
    buscables.push_back(buscable);
  }
  return buscables;
}

void marcar_publicas(std::vector<FichaBuscable>& buscables, const std::vector<protocolo::FichaPublica>& fichas,
                     const std::vector<ServidorGuardado>& guardados) {
  if (buscables.size() != fichas.size()) return;
  std::vector<std::wstring> de_guardados;
  de_guardados.reserve(guardados.size());
  for (const auto& guardado : guardados) {
    de_guardados.push_back(es_nombre_de_fabrica(guardado.nombre_servidor) ? std::wstring{} : plegar(guardado.nombre_servidor).forma);
  }
  for (std::size_t i = 0; i < fichas.size(); ++i) {
    const protocolo::FichaPublica& ficha = fichas[i];
    FichaBuscable& buscable = buscables[i];
    buscable.parece_falso = false;
    buscable.guardado = false;
    for (std::size_t j = 0; j < guardados.size(); ++j) {
      const ServidorGuardado& guardado = guardados[j];
      if (conoce_huella(guardado, ficha.huella)) {
        buscable.guardado = true;
        continue;
      }
      if ((ficha.directo && red::normalizada(guardado.direccion) == red::normalizada(*ficha.directo)) ||
          (!buscable.forma.empty() && de_guardados[j] == buscable.forma)) {
        buscable.parece_falso = true;
      }
    }
  }
}

std::vector<FilaPublica> filtrar(const std::vector<protocolo::FichaPublica>& fichas,
                                 const std::vector<FichaBuscable>& buscables, const Filtro& filtro,
                                 const PingsDeExplorar& pings) {
  std::vector<FilaPublica> filas;
  if (buscables.size() != fichas.size()) return filas;
  const std::wstring t = plegar(filtro.texto).busqueda;
  for (std::size_t i = 0; i < fichas.size(); ++i) {
    const protocolo::FichaPublica& ficha = fichas[i];
    const FichaBuscable& buscable = buscables[i];
    const bool por_nombre = t.empty() || buscable.nombre.find(t) != std::wstring::npos;
    if (!por_nombre && buscable.otros.find(t) == std::wstring::npos) continue;
    if (filtro.categoria != 0 && static_cast<std::uint8_t>(ficha.ficha.categoria) != filtro.categoria) continue;
    if (filtro.pais == kSinPais ? !ficha.ficha.pais.empty() : !filtro.pais.empty() && ficha.ficha.pais != filtro.pais) continue;
    if (filtro.con_lugar && ficha.ficha.personas >= ficha.ficha.tope) continue;
    if (filtro.sin_contrasena && ficha.ficha.con_contrasena) continue;
    filas.push_back(FilaPublica{i, por_nombre});
  }
  if (filtro.orden == OrdenPublico::ping) {
    std::vector<std::uint32_t> latencias;
    latencias.reserve(fichas.size());
    for (const auto& ficha : fichas) latencias.push_back(ping_de(ficha, pings));
    std::stable_sort(filas.begin(), filas.end(), [&](const FilaPublica& a, const FilaPublica& b) {
      if (a.por_nombre != b.por_nombre) return a.por_nombre;
      return latencias[a.cual] < latencias[b.cual];
    });
  } else {
    std::stable_sort(filas.begin(), filas.end(), [&](const FilaPublica& a, const FilaPublica& b) {
      if (a.por_nombre != b.por_nombre) return a.por_nombre;
      if (filtro.orden == OrdenPublico::personas) return fichas[a.cual].ficha.personas > fichas[b.cual].ficha.personas;
      return buscables[a.cual].nombre < buscables[b.cual].nombre;
    });
  }
  return filas;
}

}

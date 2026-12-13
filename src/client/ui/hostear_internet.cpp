#include "client/ui/hostear.h"

#include <array>
#include <string>
#include <utility>

#include "client/ui/theme.h"

namespace ventrik::ui {
namespace {

std::string con_puerto(red::Direccion direccion, std::uint16_t puerto) {
  direccion.puerto = puerto;
  return red::a_texto(direccion);
}

enum class Senal { bien, cuidado, mal, nada };

float fila(Senal senal, std::string_view texto, float x, float y, float ancho) {
  const ImVec2 centro(x + px(8), y + px(9));
  if (senal == Senal::bien) {
    dibujar_icono(*ImGui::GetWindowDrawList(), Icono::verificado, centro, px(13), tono(color::verde));
  } else {
    const ImU32 c = senal == Senal::cuidado ? color::amarillo : (senal == Senal::mal ? color::rojo : color::apagado);
    ImGui::GetWindowDrawList()->AddCircleFilled(centro, px(4.5f), tono(c));
  }
  escribir_envuelto(ImVec2(x + px(24), y), texto, color::texto2, ancho - px(24));
  return y + alto_envuelto(texto, ancho - px(24)) + px(10);
}

bool casilla_viva(std::string_view etiqueta, ImVec2 donde, bool& valor, bool deja, std::string_view aviso) {
  if (!deja) {
    apagado(aviso, [&] { casilla(etiqueta, donde, false); });
    return false;
  }
  if (casilla(etiqueta, donde, valor)) {
    valor = !valor;
    return true;
  }
  return false;
}

float caja_y_filas(Idioma idioma, RedDelPaso& red, CambioDeRed& cambio,
                   std::optional<std::pair<ImVec2, ImVec2>>& caja, float x, float y, float ancho) {
  const auto t = [&](Clave clave) { return texto(idioma, clave); };
  const std::string puerto = std::to_string(red.config.puerto);
  std::string ip = ip_local(red);
  if (ip.empty()) {
    ip = std::string(t(Clave::hostear_red_no_se_sabe));
  }
  const float ix = x + px(14);
  const float iancho = ancho - px(28);
  float yy = y + px(14);
  escribir(ImVec2(ix, yy), t(Clave::hostear_red_modem), color::texto, Letra::negrita, medida::letra);
  yy += px(26);
  const std::array<std::string, 3> pasos = {
      "1. " + con_datos(t(Clave::hostear_red_paso_1), {puerto, ip}),
      "2. " + std::string(t(Clave::hostear_red_paso_2)),
      "3. " + std::string(t(Clave::hostear_red_paso_3))};
  for (const std::string& paso : pasos) {
    escribir_envuelto(ImVec2(ix, yy), paso, color::texto2, iancho);
    yy += alto_envuelto(paso, iancho) + px(6);
  }
  yy += px(2);
  if (casilla_viva(t(Clave::hostear_red_upnp), ImVec2(ix, yy), red.config.upnp, !red.sin_upnp,
                   t(Clave::hostear_red_upnp_viejo))) {
    cambio.cambio = true;
  }
  yy += px(28);
  if (red.sin_upnp) {
    escribir_envuelto(ImVec2(ix, yy), t(Clave::hostear_red_upnp_viejo), color::amarillo, iancho,
                      medida::letra_chica);
    yy += alto_envuelto(t(Clave::hostear_red_upnp_viejo), iancho, medida::letra_chica);
  }
  yy += px(14);
  caja = std::make_pair(ImVec2(x, y), ImVec2(x + ancho, yy));
  yy += px(16);
  constexpr std::array<std::pair<Clave, Senal>, 4> kFirewall = {{
      {Clave::hostear_red_firewall_puestas, Senal::bien},
      {Clave::hostear_red_firewall_faltan, Senal::cuidado},
      {Clave::hostear_red_firewall_apagado, Senal::bien},
      {Clave::hostear_red_firewall_no_se_sabe, Senal::nada}}};
  const auto& firewall = kFirewall[static_cast<std::size_t>(red.firewall)];
  yy = fila(firewall.second, con_datos(t(Clave::hostear_red_firewall), {t(firewall.first)}), x, yy, ancho);
  if ((red.tipo == servidor::TipoDeRed::publica && !red.config.abrir_en_redes_publicas) || ip_local(red).empty()) {
    yy = fila(Senal::cuidado, t(Clave::hostear_red_local_no), x, yy, ancho);
  } else {
    yy = fila(Senal::bien, con_datos(t(Clave::hostear_red_local_responde), {ip + ":" + puerto}), x, yy, ancho);
  }
  constexpr std::array<std::pair<Clave, Senal>, 7> kAlcance = {{
      {Clave::hostear_red_sin_probar, Senal::nada},
      {Clave::hostear_red_responde, Senal::bien},
      {Clave::hostear_red_no_responde, Senal::mal},
      {Clave::hostear_red_misma_red, Senal::cuidado},
      {Clave::hostear_red_demasiadas, Senal::cuidado},
      {Clave::hostear_red_sin_relay, Senal::cuidado},
      {Clave::hostear_red_no_se_abrio, Senal::mal}}};
  constexpr std::array<Clave, 7> kPorDirectorio = {{Clave::hostear_red_sin_probar, Clave::hostear_red_responde_dir,
                                                    Clave::hostear_red_no_responde_dir,
                                                    Clave::hostear_red_misma_casa_directorio,
                                                    Clave::hostear_red_demasiadas_dir, Clave::hostear_red_sin_relay_dir,
                                                    Clave::hostear_red_no_se_abrio}};
  const cliente::Alcance alcance = red.prueba ? red.prueba->alcance : cliente::Alcance::sin_probar;
  const Clave clave_alcance = red.por_directorio ? kPorDirectorio[static_cast<std::size_t>(alcance)]
                                                 : kAlcance[static_cast<std::size_t>(alcance)].first;
  const std::string publica =
      red.prueba && red.prueba->ip_publica ? con_puerto(*red.prueba->ip_publica, red.config.puerto)
                                           : std::string(t(Clave::hostear_red_no_se_sabe));
  Senal senal = kAlcance[static_cast<std::size_t>(alcance)].second;
  if (alcance == cliente::Alcance::no_responde && (red.config.usar_relay || (red.por_directorio && red.config.upnp))) {
    senal = Senal::cuidado;
  }
  return fila(senal, con_datos(t(Clave::hostear_red_desde),
                               {con_datos(t(clave_alcance), {publica})}),
              x, yy, ancho);
}

}

float dibujar_desde_internet(Idioma idioma, RedDelPaso& red, CambioDeRed& cambio,
                             std::optional<std::pair<ImVec2, ImVec2>>& caja, float x, float y, float ancho) {
  y = caja_y_filas(idioma, red, cambio, caja, x, y, ancho);
  const auto t = [&](Clave clave) { return texto(idioma, clave); };
  const bool hay_relay = !red.config.relays.empty();
  const bool hay_destino = hay_relay || red.hay_directorio;
  y += px(4);
  const std::string probar_texto(t(Clave::hostear_red_probar));
  const float ancho_boton_probar = ancho_boton(probar_texto, Estilo::biselado);
  if (!hay_destino) {
    apagado(t(Clave::hostear_red_sin_relay_ni_dir), [&] {
      ImGui::SetCursorScreenPos(ImVec2(x, y));
      boton("##probar_internet", probar_texto, Estilo::biselado, ImVec2(ancho_boton_probar, px(36)));
    });
  } else if (red.probando) {
    ImGui::BeginDisabled();
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    boton("##probar_internet", t(Clave::hostear_red_probando), Estilo::biselado,
          ImVec2(ancho_boton(t(Clave::hostear_red_probando), Estilo::biselado), px(36)));
    ImGui::EndDisabled();
  } else {
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (boton("##probar_internet", probar_texto, Estilo::biselado, ImVec2(ancho_boton_probar, px(36)))) {
      cambio.probar = true;
    }
  }
  y += px(36);
  if (!hay_relay) {
    const Clave nota = hay_destino ? Clave::hostear_red_prueba_por_directorio : Clave::hostear_red_sin_relay_ni_dir;
    y += px(8);
    escribir_envuelto(ImVec2(x, y), t(nota), color::amarillo, ancho,
                      medida::letra_chica);
    y += alto_envuelto(t(nota), ancho, medida::letra_chica);
  }
  y += px(12);
  escribir_envuelto(ImVec2(x, y), t(Clave::hostear_red_cgnat), color::apagado, ancho, medida::letra_chica);
  y += alto_envuelto(t(Clave::hostear_red_cgnat), ancho, medida::letra_chica);
  y += px(14);
  if (casilla_viva(t(Clave::hostear_red_usar_relay), ImVec2(x, y), red.config.usar_relay, hay_relay,
                   t(Clave::hostear_red_sin_relays))) {
    if (!red.config.usar_relay) red.config.ocultar_ip = false;
    cambio.cambio = true;
  }
  y += px(30);
  if (casilla_viva(t(Clave::hostear_red_ocultar_ip), ImVec2(x, y), red.config.ocultar_ip,
                   hay_relay && red.config.usar_relay, t(Clave::hostear_red_sin_relays))) {
    cambio.cambio = true;
  }
  if (red.tipo == servidor::TipoDeRed::publica) {
    y += px(36);
    escribir_envuelto(ImVec2(x, y), t(Clave::hostear_red_publica), color::amarillo, ancho,
                      medida::letra_chica);
    y += alto_envuelto(t(Clave::hostear_red_publica), ancho, medida::letra_chica);
    y += px(8);
    if (casilla_viva(t(Clave::hostear_red_abrir_publicas), ImVec2(x, y), red.config.abrir_en_redes_publicas, true,
                     {})) {
      cambio.cambio = true;
    }
  }
  y += px(26);
  return y;
}

}

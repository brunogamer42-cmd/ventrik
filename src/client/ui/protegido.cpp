#include "client/ui/protegido.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

struct IUnknown;

#include <windows.h>

#include <imgui.h>

namespace ventrik::ui {
namespace {
void borrar_campo(Campo& campo) {
  SecureZeroMemory(campo.data(), campo.size());
  olvidar_lo_escrito();
}
}

std::string texto_de_tamano(Idioma idioma, std::uint64_t bytes) {
  const std::uint64_t kib = 1024;
  const std::uint64_t mib = 1024 * 1024;
  const std::uint64_t gib = 1024 * mib;
  if (bytes < mib) {
    const std::string cantidad = std::to_string(std::max<std::uint64_t>(1, (bytes + kib - 1) / kib));
    return con_datos(texto(idioma, Clave::protegido_kb), {cantidad});
  }
  if (bytes < 10 * gib) {
    const std::string cantidad = std::to_string((bytes + mib / 2) / mib);
    return con_datos(texto(idioma, Clave::protegido_mb), {cantidad});
  }
  const std::string cantidad = std::to_string((bytes + gib / 2) / gib);
  return con_datos(texto(idioma, Clave::protegido_gb), {cantidad});
}

void abrir_protegido(DialogoProtegido& dialogo, std::string nombre, std::uint64_t tamano, std::string canal,
                     bool servidor_rechaza, bool falta_base) {
  dialogo.nombre = std::move(nombre);
  dialogo.tamano = tamano;
  dialogo.canal = std::move(canal);
  dialogo.servidor_rechaza = servidor_rechaza;
  dialogo.falta_base = falta_base;
  dialogo.abierto = true;
  dialogo.abrir = true;
  dialogo.estado = EstadoProtegido::escribiendo;
  dialogo.error.clear();
  borrar_campo(dialogo.contrasena);
}

void avance_protegido(DialogoProtegido& dialogo, cliente::Etapa etapa) {
  if (!dialogo.abierto) {
    return;
  }
  switch (etapa) {
    case cliente::Etapa::bajando_base:
      dialogo.estado = EstadoProtegido::bajando_base;
      break;
    case cliente::Etapa::abriendo:
      dialogo.estado = EstadoProtegido::abriendo;
      break;
    case cliente::Etapa::analizando:
      dialogo.estado = EstadoProtegido::analizando;
      break;
  }
}

void fin_protegido(Idioma idioma, DialogoProtegido& dialogo, cliente::Motivo motivo) {
  dialogo.estado = EstadoProtegido::escribiendo;
  borrar_campo(dialogo.contrasena);
  if (motivo == cliente::Motivo::listo || motivo == cliente::Motivo::cancelado) {
    dialogo.abierto = false;
    dialogo.error.clear();
  } else {
    dialogo.error = std::string(texto(idioma, cliente::clave_de_motivo(motivo)));
    dialogo.enfocar = true;
  }
}

void pedir_protegido(DialogoProtegido& dialogo, PedidoProtegido pedido) {
  if (dialogo.id == 0) {
    dialogo.id = pedido.id;
    abrir_protegido(dialogo, std::move(pedido.nombre), pedido.tamano, std::move(pedido.canal), pedido.servidor_rechaza,
                    pedido.falta_base);
    return;
  }
  if (pedido.id == dialogo.id) {
    return;
  }
  const bool ya_esta = std::any_of(dialogo.en_cola.begin(), dialogo.en_cola.end(),
                                   [id = pedido.id](const PedidoProtegido& p) { return p.id == id; });
  if (ya_esta) {
    return;
  }
  dialogo.en_cola.push_back(std::move(pedido));
}

void avance_protegido_de(DialogoProtegido& dialogo, std::uint32_t id, cliente::Etapa etapa) {
  if (id == 0 || id != dialogo.id) {
    return;
  }
  avance_protegido(dialogo, etapa);
}

void sacar_de_la_cola(DialogoProtegido& dialogo, std::uint32_t id) {
  dialogo.en_cola.erase(std::remove_if(dialogo.en_cola.begin(), dialogo.en_cola.end(),
                                       [id](const PedidoProtegido& p) { return p.id == id; }),
                        dialogo.en_cola.end());
}

void fin_protegido_de(Idioma idioma, DialogoProtegido& dialogo, std::uint32_t id, cliente::Motivo motivo) {
  const bool termino = motivo == cliente::Motivo::listo || motivo == cliente::Motivo::cancelado;
  if (termino) {
    sacar_de_la_cola(dialogo, id);
  }
  if (id == 0 || id != dialogo.id) {
    return;
  }
  fin_protegido(idioma, dialogo, motivo);
  if (termino) {
    dialogo.id = 0;
  }
}

std::uint32_t siguiente_protegido(DialogoProtegido& dialogo) {
  std::uint32_t cancelar = 0;
  if (dialogo.id != 0 && !dialogo.abierto) {
    cancelar = std::exchange(dialogo.id, 0);
  }
  if (dialogo.id == 0 && !dialogo.abierto && !dialogo.en_cola.empty()) {
    PedidoProtegido pedido = std::move(dialogo.en_cola.front());
    dialogo.en_cola.pop_front();
    pedir_protegido(dialogo, std::move(pedido));
  }
  return cancelar;
}

void dibujar_protegido(Idioma idioma, DialogoProtegido& dialogo) {
  const auto t = [idioma](Clave clave) { return texto(idioma, clave); };

  if (std::exchange(dialogo.abrir, false)) {
    ImGui::OpenPopup("##protegido");
  }

  const ImVec2 pantalla = ImGui::GetIO().DisplaySize;
  const float ancho = std::min(px(540), pantalla.x - px(20));
  const float margen = px(23);
  const float interior = ancho - 2 * margen;

  const std::string_view explicacion = t(Clave::protegido_explicacion);
  const std::string_view privacidad = t(Clave::protegido_privacidad);
  const std::string_view nota = dialogo.servidor_rechaza ? t(Clave::negado_comprimidos_rechazados)
                                : (dialogo.falta_base && dialogo.estado == EstadoProtegido::escribiendo)
                                    ? t(Clave::protegido_sin_base)
                                    : std::string_view();

  const float alto_explicacion = alto_envuelto(explicacion, interior);
  const float ancho_privacidad = interior - px(56);
  const float alto_privacidad =
      std::max(px(56), alto_envuelto(privacidad, ancho_privacidad, medida::letra_chica) + px(24));
  const float alto_nota = nota.empty() ? 0.0f : alto_envuelto(nota, interior, medida::letra_chica) + px(10);
  const float alto_error =
      dialogo.error.empty() ? 0.0f : alto_envuelto(dialogo.error, interior, medida::letra_chica) + px(10);
  const float alto = px(22) + px(40) + px(64) + px(18) + alto_explicacion + px(18) + px(76) + alto_nota + alto_error +
                     alto_privacidad + px(20) + px(medida::alto_principal) + px(22);

  ImGui::SetNextWindowPos(ImVec2(pantalla.x * 0.5f, pantalla.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(ancho, alto));
  if (!ImGui::BeginPopupModal("##protegido", nullptr,
                              ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                  ImGuiWindowFlags_NoScrollbar)) {
    return;
  }

  if (!dialogo.abierto) {
    cerrar_ventana_emergente();
    ImGui::EndPopup();
    return;
  }

  ImDrawList& dibujo = *ImGui::GetWindowDrawList();
  const ImVec2 desde = ImGui::GetWindowPos();
  triangulos(dibujo, desde, ImVec2(desde.x + ancho, desde.y + alto));
  const float x = desde.x + margen;
  float y = desde.y + px(22);

  escribir_cortado(ImVec2(x, y), interior, t(Clave::protegido_titulo), color::texto, Letra::titulo, medida::letra_panel);
  y += px(40);

  const ImVec2 caja_desde(x, y);
  const ImVec2 caja_hasta(x + interior, y + px(64));
  dibujo.AddRectFilled(caja_desde, caja_hasta, tono(color::pozo));
  dibujo.AddRect(caja_desde, caja_hasta, tono(color::linea));

  const ImVec2 icono_desde(x + px(11), y + px(11));
  const ImVec2 icono_hasta(icono_desde.x + px(42), icono_desde.y + px(42));
  const auto puntos_icono = corte_abajo_derecha(icono_desde, icono_hasta, px(8));
  dibujo.AddConvexPolyFilled(puntos_icono.data(), static_cast<int>(puntos_icono.size()), tono(color::elevado));

  const ImVec2 comp_desde(icono_desde.x + (px(42) - px(12)) / 2, icono_desde.y + (px(42) - px(16)) / 2);
  const ImVec2 comp_hasta(comp_desde.x + px(12), comp_desde.y + px(16));
  dibujo.AddRect(comp_desde, comp_hasta, tono(color::texto2), 0, 0, px(1.5f));
  const float eje_x = comp_desde.x + px(12) / 2;
  const float centro_base = comp_desde.y + px(16) / 2 + px(2);
  for (std::uint8_t fila = 0; fila < 3; ++fila) {
    const float centro = centro_base + (static_cast<float>(fila) - 1.0f) * px(5);
    dibujo.AddRectFilled(ImVec2(eje_x - px(3) / 2, centro - px(2) / 2), ImVec2(eje_x + px(3) / 2, centro + px(2) / 2),
                         tono(color::texto2));
  }

  escribir_cortado(ImVec2(x + px(66), y + px(13)), interior - px(78), dialogo.nombre, color::texto, Letra::fuerte,
                   medida::letra);
  const std::string tam_str = texto_de_tamano(idioma, dialogo.tamano);
  escribir_cortado(ImVec2(x + px(66), y + px(35)), interior - px(78),
                   con_datos(t(Clave::protegido_detalle), {tam_str, dialogo.canal}), color::apagado, Letra::normal,
                   medida::letra_chica);
  y += px(64) + px(18);

  escribir_envuelto(ImVec2(x, y), explicacion, color::texto2, interior);
  y += alto_explicacion + px(18);

  bool confirmar = false;
  if (dialogo.estado == EstadoProtegido::escribiendo && !dialogo.servidor_rechaza) {
    escribir(ImVec2(x, y), t(Clave::protegido_contrasena), color::apagado, Letra::normal, medida::letra_chica);
    if (std::exchange(dialogo.enfocar, false) || ImGui::IsWindowAppearing()) {
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetCursorScreenPos(ImVec2(x, y + px(20)));
    confirmar = campo("##contrasena_protegido", "", dialogo.contrasena, ImVec2(interior, px(44)), Icono::ninguno,
                      ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_Password, color::pozo);
    confirmar = confirmar || (ImGui::IsItemActive() && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                                                        ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)));
  } else if (dialogo.estado != EstadoProtegido::escribiendo) {
    const Clave clave_etapa = dialogo.estado == EstadoProtegido::abriendo     ? Clave::protegido_abriendo
                              : dialogo.estado == EstadoProtegido::analizando ? Clave::protegido_analizando
                                                                              : Clave::protegido_bajando_base;
    escribir(ImVec2(x, y + px(30)), t(clave_etapa), color::texto, Letra::fuerte, medida::letra);
  }
  y += px(76);

  if (!nota.empty()) {
    escribir_envuelto(ImVec2(x, y), nota, dialogo.servidor_rechaza ? color::rojo : color::amarillo, interior,
                      medida::letra_chica);
    y += alto_nota;
  }

  if (!dialogo.error.empty()) {
    escribir_envuelto(ImVec2(x, y), dialogo.error, color::rojo, interior, medida::letra_chica);
    y += alto_error;
  }

  dibujo.AddRectFilled(ImVec2(x, y), ImVec2(x + interior, y + alto_privacidad), tono(color::fondo));
  dibujo.AddRectFilled(ImVec2(x, y), ImVec2(x + px(3), y + alto_privacidad), tono(color::celeste));
  dibujar_icono(dibujo, Icono::candado, ImVec2(x + px(23), y + px(22)), px(medida::icono), tono(color::celeste));
  escribir_envuelto(ImVec2(x + px(44), y + px(12)), privacidad, color::texto2, ancho_privacidad, medida::letra_chica);
  y += alto_privacidad + px(20);

  const std::string_view si = t(Clave::protegido_analizar);
  const std::string_view no = t(Clave::inicio_cancelar);
  const float ancho_si = ancho_boton(si, Estilo::principal);
  const float ancho_no = ancho_boton(no, Estilo::esquineros);

  ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_si, y));
  const bool apagar = dialogo.estado != EstadoProtegido::escribiendo || dialogo.servidor_rechaza;
  if (apagar) {
    ImGui::BeginDisabled();
  }
  const bool aprieta_analizar =
      boton("##analizar_protegido", si, Estilo::principal, ImVec2(ancho_si, px(medida::alto_principal)));
  if (apagar) {
    ImGui::EndDisabled();
  }
  confirmar = (confirmar || aprieta_analizar) && !apagar;

  ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_si - px(8) - ancho_no, y));
  const bool cancelar =
      boton("##cancelar_protegido", no, Estilo::esquineros, ImVec2(ancho_no, px(medida::alto_esquineros))) ||
      ImGui::IsKeyPressed(ImGuiKey_Escape);

  if (cancelar) {
    const bool trabajando = dialogo.estado != EstadoProtegido::escribiendo;
    cerrar_ventana_emergente();
    dialogo.abierto = false;
    dialogo.estado = EstadoProtegido::escribiendo;
    dialogo.error.clear();
    borrar_campo(dialogo.contrasena);
    if (trabajando && dialogo.al_cancelar) {
      dialogo.al_cancelar();
    }
  } else if (confirmar) {
    const std::string_view escrita(dialogo.contrasena.data());
    if (escrita.empty()) {
      dialogo.error = std::string(t(Clave::protegido_falta_contrasena));
      dialogo.enfocar = true;
    } else if (!cliente::es_contrasena_valida(escrita)) {
      dialogo.error = std::string(t(Clave::protegido_contrasena_invalida));
      dialogo.enfocar = true;
      borrar_campo(dialogo.contrasena);
    } else {
      cifrado::Secreto secreto = cifrado::secreto_de(escrita);
      borrar_campo(dialogo.contrasena);
      dialogo.error.clear();
      dialogo.estado = dialogo.falta_base ? EstadoProtegido::bajando_base : EstadoProtegido::abriendo;
      if (dialogo.al_analizar) {
        dialogo.al_analizar(std::move(secreto));
      }
    }
  }

  ImGui::EndPopup();
}

}

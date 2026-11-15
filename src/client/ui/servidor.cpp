#include "client/ui/servidor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <optional>
#include <utility>

#include <windows.h>

#include "client/descargas.h"
#include "client/guardados.h"
#include "client/horas.h"
#include "client/ui/inicio.h"
#include "client/ui/menu_avisos.h"
#include "common/cifrado/base32.h"
#include "common/cifrado/totp.h"
#include "common/tipos_de_archivo.h"
#include "common/utf.h"

namespace ventrik::ui {
namespace {
using protocolo::TipoCanal;

constexpr float kMargenChat = 36;
constexpr float kSangria = 40;
constexpr float kAltoCabecera = 50;
constexpr float kAltoAbajo = 82;
constexpr float kAltoPanelVoz = 102;
constexpr float kAltoPanelSinVoz = 147;
constexpr float kAnchoMaximoSusurro = 360;
constexpr float kAnchoFlotante = 255;
constexpr float kAltoFlotanteTecla = 212;
constexpr float kAltoFlotanteVoz = 268;
constexpr float kAltoFlotanteSalida = 100;
constexpr float kAltoFlotantePersona = 172;
constexpr float kMargenSalir = 8;
constexpr float kAltoDia = 30;
constexpr float kAltoGrupo = 27;
constexpr float kArribaMensajes = 28;
constexpr std::uint64_t kMsPorDia = 24ull * 60 * 60 * 1000;
constexpr float kAnchoTarjeta = 376;
constexpr float kAltoTarjeta = 54;

std::optional<std::size_t> lugar(const std::vector<std::uint64_t>& ids, std::uint64_t id) {
  const auto encontrado = std::lower_bound(ids.begin(), ids.end(), id);
  return encontrado != ids.end() && *encontrado == id
             ? std::optional<std::size_t>(static_cast<std::size_t>(encontrado - ids.begin()))
             : std::nullopt;
}

float alto_de(const cliente::MensajeDeChat& mensaje, float ancho) {
  const float alto_texto = mensaje.texto.empty() ? 0.0f : alto_envuelto(mensaje.texto, ancho);
  return alto_texto + (mensaje.adjunto ? px(kAltoTarjeta) + (mensaje.texto.empty() ? px(4) : px(8)) : 0.0f);
}

float actualizar(Alturas& alturas, const cliente::Chat& chat, float ancho) {
  const bool mismo = alturas.canal == chat.canal && alturas.ancho == ancho;
  if (mismo && alturas.ids.size() == chat.mensajes.size() && alturas.desde.size() == chat.mensajes.size() + 1 &&
      (chat.mensajes.empty() ||
       (alturas.ids.front() == chat.mensajes.front().id && alturas.ids.back() == chat.mensajes.back().id))) {
    return 0;
  }
  Alturas nuevas{chat.canal, ancho, false, {}, {}, {}, {0}, {}, {}};
  for (const auto& mensaje : chat.mensajes) {
    const auto viejo = mismo ? lugar(alturas.ids, mensaje.id) : std::nullopt;
    nuevas.ids.push_back(mensaje.id);
    nuevas.dias.push_back(viejo ? alturas.dias[*viejo] : cliente::dia_local(mensaje.hora_ms));
    nuevas.textos.push_back(viejo ? alturas.textos[*viejo] : alto_de(mensaje, ancho));
    nuevas.horas.push_back(viejo ? std::move(alturas.horas[*viejo]) : cliente::hora_local(mensaje.hora_ms));
  }
  for (std::size_t i = 0; i < nuevas.ids.size(); ++i) {
    const bool nuevo = i == 0 || nuevas.dias[i] != nuevas.dias[i - 1];
    nuevas.nuevo_dia.push_back(nuevo);
    nuevas.desde.push_back(nuevas.desde.back() + (nuevo ? px(kAltoDia) : 0) + px(20) + nuevas.textos[i] + px(11));
  }
  float corrido = 0;
  if (mismo && !alturas.ids.empty() && !nuevas.ids.empty()) {
    if (const auto viejo_en_nuevas = lugar(nuevas.ids, alturas.ids.front())) {
      corrido = nuevas.desde[*viejo_en_nuevas + 1] - alturas.desde[1];
    } else if (const auto nuevo_en_viejas = lugar(alturas.ids, nuevas.ids.front())) {
      corrido = nuevas.desde[1] - alturas.desde[*nuevo_en_viejas + 1];
    }
  }
  alturas = std::move(nuevas);
  return corrido;
}

template <typename Armar>
const std::string& guardado(TextoGuardado& lugar, Idioma idioma, std::uint64_t dato, std::string_view nombre,
                            Armar&& armar) {
  if (lugar.idioma != idioma.indice || lugar.dato != dato || lugar.nombre != nombre) {
    lugar.idioma = idioma.indice;
    lugar.dato = dato;
    lugar.nombre.assign(nombre);
    lugar.texto = armar();
  }
  return lugar.texto;
}

class Dibujo {
 public:
  Dibujo(PantallaServidor& pantalla, cliente::Sala& sala)
      : pantalla_(pantalla), sala_(sala), ancho_(ImGui::GetIO().DisplaySize.x),
        alto_(ImGui::GetIO().DisplaySize.y), ahora_(cliente::ahora_ms()) {
    const auto yo = sala_.usuarios().find(sala_.tu_id());
    mi_nombre_ = yo != sala_.usuarios().end() ? std::string_view(yo->second.nombre) : std::string_view();
    if (ahora_ / 60000 != pantalla_.minuto) {
      pantalla_.minuto = ahora_ / 60000;
      pantalla_.hoy = cliente::dia_local(ahora_);
      pantalla_.ayer = cliente::dia_local(ahora_ - kMsPorDia);
    }
  }

  PedidoServidor dibujar() {
    barra();
    lateral();
    chat();
    estado();
    dialogo();
    peligroso();
    dibujar_protegido(pantalla_.idioma, pantalla_.protegido);
    segundo_paso();
    avisos_de_seguridad();
    EleccionDeAvisos eleccion = dialogo_avisos(pantalla_.idioma, pantalla_.nombre_servidor, pantalla_.avisos,
                                               &sala_.canales(), ahora_, pantalla_.abrir_avisos);
    if (eleccion.avisos) {
      pedido_.avisos = std::move(eleccion.avisos);
    }
    pedido_.guardar = pedido_.guardar || eleccion.cerrado;
    return std::move(pedido_);
  }

 private:
  std::string_view t(Clave clave) const { return texto(pantalla_.idioma, clave); }

  const std::string& llega_en(std::string_view etapa) const {
    auto& etapas = pantalla_.textos.etapas;
    auto cual = std::find_if(etapas.begin(), etapas.end(), [etapa](const TextoGuardado& e) { return e.nombre == etapa; });
    TextoGuardado& lugar = cual != etapas.end() ? *cual : etapas.emplace_back();
    return guardar(lugar, 0, [&] { return con_datos(t(Clave::inicio_llega_en), {etapa}); }, etapa);
  }

  template <typename Armar>
  const std::string& guardar(TextoGuardado& lugar, std::uint64_t dato, Armar&& armar, std::string_view nombre = {}) const {
    return guardado(lugar, pantalla_.idioma, dato, nombre, std::forward<Armar>(armar));
  }

  const Cara& cara(const std::string& nombre) const {
    auto& caras = pantalla_.caras;
    auto encontrada = caras.find(nombre);
    if (encontrada == caras.end()) {
      if (caras.size() >= kTopeCaras) {
        caras.clear();
      }
      encontrada = caras.emplace(nombre, Cara{iniciales(nombre), color_de_avatar(nombre)}).first;
    }
    return encontrada->second;
  }

  void agregar(std::vector<cliente::Orden> ordenes) {
    std::move(ordenes.begin(), ordenes.end(), std::back_inserter(pedido_.ordenes));
  }

  void abrir(Dialogo cual, std::uint32_t canal, std::string_view nombre, bool solo_admins) {
    pantalla_.dialogo = cual;
    pantalla_.abrir_dialogo = true;
    pantalla_.id_dialogo = canal;
    poner(pantalla_.nombre_dialogo, nombre);
    pantalla_.marca_dialogo = solo_admins ? 1 : 0;
    pantalla_.error_dialogo.clear();
  }

  bool callado(std::uint32_t canal) const {
    return cliente::silenciado(cliente::ajuste_de(pantalla_.avisos, canal), ahora_);
  }

  void menu_de_canal(const protocolo::CanalInfo& canal) {
    if (!ImGui::BeginPopupContextItem("##menu")) {
      return;
    }
    const bool voz = canal.tipo == TipoCanal::voz;
    titulo_de_menu(voz ? canal.nombre : "#" + canal.nombre);
    if (!voz && ImGui::MenuItem(std::string(t(Clave::avisos_marcar_leido)).c_str(), nullptr, false,
                                sala_.nuevos(canal.id) > 0)) {
      pedido_.leidos.push_back(canal.id);
    }
    if (voz && ImGui::MenuItem(std::string(t(Clave::avisos_entrar)).c_str(), nullptr, false,
                               canal.id != sala_.tu_canal())) {
      agregar(sala_.elegir_voz(canal.id));
    }
    if (voz && ImGui::MenuItem(std::string(t(Clave::avisos_ver_chat)).c_str(), nullptr, false,
                               canal.id == sala_.tu_canal() && sala_.mirando() != 0)) {
      agregar(sala_.elegir_voz(canal.id));
    }
    if (auto avisos = ui::menu_de_canal(pantalla_.idioma, pantalla_.avisos, canal, ahora_)) {
      pedido_.avisos = std::move(avisos);
      pedido_.guardar = true;
    }
    if (voz) {
      nota_de_menu(t(Clave::avisos_nota_chat));
    }
    ImGui::Separator();
    const std::string editar(t(Clave::avisos_editar_canal));
    if (!sala_.admin()) {
      ImGui::MenuItem(editar.c_str(), std::string(t(Clave::avisos_admins)).c_str(), false, false);
    } else if (ImGui::MenuItem(editar.c_str())) {
      abrir(Dialogo::cambiar, canal.id, canal.nombre, canal.solo_admins);
    }
    if (sala_.admin() && canal.id != protocolo::kCanalGeneral &&
        ImGui::MenuItem(std::string(t(Clave::servidor_menu_borrar)).c_str())) {
      abrir(Dialogo::borrar, canal.id, canal.nombre, false);
    }
    ImGui::EndPopup();
  }

  std::uint64_t perdida_por_mil() const {
    std::uint64_t perdidos = 0;
    std::uint64_t recibidos = 0;
    for (const Muestra& muestra : pantalla_.grafico) {
      perdidos += muestra.perdidos;
      recibidos += muestra.recibidos;
    }
    return perdidos + recibidos == 0 ? 0 : perdidos * 1000 / (perdidos + recibidos);
  }

  std::string perdida(Clave clave) const {
    const std::uint64_t por_mil = perdida_por_mil();
    return con_datos(t(clave), {std::to_string(por_mil / 10), std::to_string(por_mil % 10)});
  }

  std::string personas(std::uint32_t canal) const {
    return std::to_string(sala_.en_canal(canal).size());
  }

  const std::string& nombre_de_la_tecla() const {
    return guardar(pantalla_.textos.tecla, pantalla_.tecla, [&] { return nombre_tecla(pantalla_.idioma, pantalla_.tecla); });
  }

  void barra() {
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const float alto = px(medida::alto_barra);
    dibujo.AddRectFilled(ImVec2(0, 0), ImVec2(ancho_, alto), tono(color::panel));
    dibujo.AddRectFilled(ImVec2(0, alto), ImVec2(ancho_, alto + 1), tono(color::borde_oscuro));
    triangulos(dibujo, ImVec2(0, 0), ImVec2(ancho_, alto));
    emblema(ImVec2(px(12), px(8)), px(42), pantalla_.logo);
    const ImVec2 nombre = medir(pantalla_.nombre_servidor, Letra::titulo, medida::letra_servidor);
    escribir(ImVec2(px(63), px(8)), pantalla_.nombre_servidor, color::texto, Letra::titulo, medida::letra_servidor);
    const auto& servidor = pantalla_.avisos.servidor;
    const bool servidor_callado = cliente::silenciado(servidor, ahora_);
    const float medio_nombre = px(8) + nombre.y / 2;
    float fin_nombre = px(63) + nombre.x + px(6);
    if (servidor_callado) {
      dibujar_icono_tachado(dibujo, Icono::campana, ImVec2(fin_nombre + px(7), medio_nombre), px(13),
                            tono(color::apagado));
      fin_nombre += px(18);
    }
    dibujar_icono(dibujo, Icono::flecha_abajo, ImVec2(fin_nombre + px(7), medio_nombre), px(10), tono(color::apagado));
    fin_nombre += px(14);
    ImGui::SetCursorScreenPos(ImVec2(px(63), px(8)));
    if (ImGui::InvisibleButton("##nombre", ImVec2(fin_nombre - px(63), nombre.y), ImGuiButtonFlags_EnableNav)) {
      ImGui::OpenPopup("##servidor");
    }
    const std::string_view pronto = t(Clave::servidor_chip_pronto);
    float debajo = ancho_chip(pronto);
    if (servidor_callado) {
      const std::string& hasta = guardar(pantalla_.textos.silenciado, servidor.silenciado_hasta,
                                         [&] { return estado_de_silencio(pantalla_.idioma, servidor); });
      escribir(ImVec2(px(63), px(36)), hasta, color::apagado, Letra::normal, medida::letra_chica);
      debajo = medir(hasta, Letra::normal, medida::letra_chica).x;
    } else {
      ImGui::SetCursorScreenPos(ImVec2(px(63), px(35)));
      chip(ImGui::GetCursorScreenPos(), pronto);
      ImGui::InvisibleButton("##frase", ImVec2(debajo, px(16)));
      cartel(t(Clave::servidor_frase_pronto));
    }

    float x = ancho_;
    if (sala_.tu_canal() == 0) {
      const std::string_view sin_voz = t(Clave::servidor_sin_voz);
      x -= px(12) + medir(sin_voz, Letra::normal, medida::letra).x;
      escribir_en(x, alto / 2, sin_voz, color::apagado);
    } else {
      const bool sin_audio = (pantalla_.silencio & protocolo::kSilencioAudio) != 0;
      const Clave estado = sin_audio                   ? Clave::servidor_sin_audio_ni_microfono
                           : pantalla_.silencio != 0   ? Clave::servidor_microfono_silenciado
                           : pantalla_.transmitiendo   ? Clave::servidor_transmitiendo
                                                       : Clave::servidor_sin_transmitir;
      const std::string_view susurro = pantalla_.susurrando > 0 && pantalla_.susurrando <= pantalla_.susurros.size()
                                           ? std::string_view(pantalla_.susurros[pantalla_.susurrando - 1U])
                                           : std::string_view();
      float ancho_etiqueta = susurro.empty() ? 0 : std::min(ancho_transmitiendo(susurro), px(kAnchoMaximoSusurro));
      for (const Clave cual : {Clave::servidor_transmitiendo, Clave::servidor_sin_transmitir,
                               Clave::servidor_microfono_silenciado, Clave::servidor_sin_audio_ni_microfono}) {
        ancho_etiqueta = std::max(ancho_etiqueta, ancho_transmitiendo(t(cual)));
      }
      x -= px(6) + ancho_etiqueta;
      const ImVec2 lugar_etiqueta(x, (alto - px(medida::alto_transmitiendo)) / 2);
      if (pantalla_.silencio != 0) {
        aviso_silencio(lugar_etiqueta, ancho_etiqueta, t(estado), sin_audio ? Icono::auriculares : Icono::microfono);
      } else if (!susurro.empty()) {
        ImGui::PushClipRect(lugar_etiqueta, ImVec2(lugar_etiqueta.x + ancho_etiqueta, alto), true);
        etiqueta_transmitiendo(lugar_etiqueta, ancho_etiqueta, susurro, true);
        ImGui::PopClipRect();
      } else {
        etiqueta_transmitiendo(lugar_etiqueta, ancho_etiqueta, t(estado), pantalla_.transmitiendo);
      }
      if (!pantalla_.por_voz) {
        const std::string& tecla_elegida = nombre_de_la_tecla();
        x -= px(9) + ancho_tecla(tecla_elegida);
        tecla(ImVec2(x, (alto - px(medida::alto_tecla)) / 2), tecla_elegida, color::pozo);
      }
      const std::string_view hablar_con =
          t(pantalla_.por_voz ? Clave::servidor_activacion_por_voz : Clave::servidor_hablar_con);
      x -= px(9) + medir(hablar_con, Letra::normal, medida::letra).x;
      escribir_en(x, alto / 2, hablar_con, color::apagado);
    }
    const std::string_view rendimiento = t(Clave::inicio_modo_rendimiento);
    const std::string_view visual = t(Clave::inicio_modo_visual);
    x -= px(10) + ancho_selector_modo(rendimiento, visual);
    ImGui::SetCursorScreenPos(ImVec2(x, (alto - px(44)) / 2));
    selector_modo(rendimiento, visual, llega_en("10"));

    struct Boton {
      Clave clave;
      Icono icono;
      const char* etapa;
      const char* id;
    };
    std::vector<Boton> botones = {{Clave::servidor_servidores, Icono::servidor, "6", "##servidores"},
                                  {Clave::servidor_perfil, Icono::persona, "10", "##perfil"}};
    if (sala_.admin()) {
      botones.push_back({Clave::servidor_personalizar, Icono::lapiz, "10", "##personalizar"});
    }
    botones.push_back({Clave::inicio_ajustes, Icono::ajustes, nullptr, "##ajustes"});
    botones.push_back({Clave::inicio_desconectar, Icono::encendido, nullptr, "##desconectar"});
    float desde = std::max(fin_nombre, px(63) + debajo) + px(12);
    float necesario = 0;
    for (const Boton& cual : botones) {
      necesario += ancho_boton(t(cual.clave), Estilo::biselado, cual.icono) + px(4);
    }
    const bool solo_iconos = desde + necesario > x - px(8);
    for (const Boton& cual : botones) {
      const std::string_view etiqueta = solo_iconos ? std::string_view() : t(cual.clave);
      const float ancho = solo_iconos ? px(medida::alto_biselado) : ancho_boton(etiqueta, Estilo::biselado, cual.icono);
      const ImVec2 tamano(ancho, px(medida::alto_biselado));
      ImGui::SetCursorScreenPos(ImVec2(desde, (alto - tamano.y) / 2));
      if (cual.etapa == nullptr) {
        const bool tocado = boton(cual.id, etiqueta, Estilo::biselado, tamano, cual.icono);
        (cual.clave == Clave::inicio_ajustes ? pedido_.ajustes : pedido_.desconectar) = tocado;
        if (solo_iconos) {
          cartel(t(cual.clave));
        }
      } else {
        apagado(solo_iconos ? con_datos(t(Clave::servidor_boton_y_etapa), {t(cual.clave), llega_en(cual.etapa)})
                            : llega_en(cual.etapa),
                [&] { boton(cual.id, etiqueta, Estilo::biselado, tamano, cual.icono); });
      }
      desde += ancho + px(4);
    }
    menu_servidor_abierto(alto);
  }

  void menu_servidor_abierto(float alto) {
    ImGui::SetNextWindowPos(ImVec2(px(63), alto));
    if (!ImGui::BeginPopup("##servidor")) {
      return;
    }
    const EleccionDeServidor eleccion =
        menu_servidor(pantalla_.idioma, pantalla_.avisos, true, sala_.dueno() ? protocolo::Rol::dueno
                                                                  : sala_.admin() ? protocolo::Rol::admin
                                                                                  : protocolo::Rol::ninguno,
                      ahora_);
    if (eleccion.liberar_nombre || eleccion.quitar_segundo_paso) {
      abrir(eleccion.liberar_nombre ? Dialogo::liberar : Dialogo::quitar_segundo_paso, 0, "", false);
    }
    if (eleccion.avisos) {
      pedido_.avisos = eleccion.avisos;
      pedido_.guardar = true;
    }
    pantalla_.abrir_avisos = pantalla_.abrir_avisos || eleccion.abrir_avisos;
    if (eleccion.marcar_todo) {
      for (const auto& canal : sala_.canales()) {
        pedido_.leidos.push_back(canal.id);
      }
    }
    pedido_.desconectar = pedido_.desconectar || eleccion.desconectar;
    pedido_.configurar = eleccion.configurar;
    pedido_.invitar = eleccion.invitar;
    ImGui::EndPopup();
  }

  void lateral() {
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const float arriba = px(medida::alto_barra) + 1;
    const float abajo = alto_ - px(medida::alto_estado);
    const float derecha = px(medida::ancho_lateral);
    dibujo.AddRectFilled(ImVec2(0, arriba), ImVec2(derecha, abajo), tono(color::panel));
    dibujo.AddRectFilled(ImVec2(derecha - 1, arriba), ImVec2(derecha, abajo), tono(color::borde_oscuro));
    triangulos(dibujo, ImVec2(0, arriba), ImVec2(derecha - 1, abajo));
    escribir_en(px(12), arriba + px(24), t(Clave::servidor_canales), color::texto, Letra::titulo, medida::letra_bloque);
    const std::size_t cuantos = sala_.usuarios().size();
    const std::string& conectados = guardar(pantalla_.textos.conectados, cuantos, [&] {
      return con_datos(t(Clave::servidor_conectados), {std::to_string(cuantos)});
    });
    escribir_en(derecha - px(12) - medir(conectados, Letra::normal, medida::letra_chica).x, arriba + px(25), conectados,
                color::apagado, Letra::normal, medida::letra_chica);
    ImGui::SetCursorScreenPos(ImVec2(px(10), arriba + px(46)));
    apagado(t(Clave::servidor_pronto), [&] {
      campo("##buscar", t(Clave::servidor_buscar_usuario), pantalla_.buscar, ImVec2(derecha - px(21), px(34)),
            Icono::lupa, 0, color::pozo);
    });
    const float lista = arriba + px(90);
    const bool en_voz = sala_.tu_canal() != 0;
    const float audio = abajo - px(9 + (en_voz ? kAltoPanelVoz : kAltoPanelSinVoz));
    ImGui::SetCursorScreenPos(ImVec2(0, lista));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, px(medida::barra_lista));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 0);
    for (const auto& [cual, valor] : {std::make_pair(ImGuiCol_ScrollbarBg, color::pozo),
                                      std::make_pair(ImGuiCol_ScrollbarGrab, color::borde_contorneado),
                                      std::make_pair(ImGuiCol_ScrollbarGrabHovered, color::apagado),
                                      std::make_pair(ImGuiCol_ScrollbarGrabActive, color::apagado)}) {
      ImGui::PushStyleColor(cual, valor);
    }
    ImGui::BeginChild("##canales", ImVec2(derecha - px(4), audio - px(2) - lista));
    canales();
    ImGui::EndChild();
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
    const ImVec2 panel(px(10), audio);
    const ImVec2 fin(derecha - px(10), abajo - px(9));
    dibujo.AddRectFilled(panel, fin, tono(color::pozo));
    triangulos(dibujo, panel, fin);
    const float x = panel.x + px(12);
    const float hasta = fin.x - px(12);
    fila_canal(ImVec2(x, panel.y), hasta, en_voz);
    if (en_voz) {
      dibujo.AddRectFilled(ImVec2(x - px(1), panel.y + px(46)), ImVec2(hasta, panel.y + px(52)),
                           tono(pantalla_.transmitiendo || pantalla_.susurrando != 0 ? color::naranja : color::linea));
    } else {
      escribir_envuelto(ImVec2(x - px(1), panel.y + px(47)), t(Clave::servidor_sin_voz_linea), color::apagado,
                        hasta - x, medida::letra_chica);
    }
    botones_de_audio(ImVec2(x, fin.y - px(38)), hasta);
  }

  void fila_canal(ImVec2 desde, float derecha, bool en_voz) {
    const float medio = desde.y + px(en_voz ? 24.0f : 25.0f);
    const auto* canal = sala_.canal(en_voz ? sala_.tu_canal() : pantalla_.ultima_voz);
    const bool volver = !en_voz && canal != nullptr && canal->tipo == TipoCanal::voz;
    const std::string_view boton_texto =
        en_voz ? t(Clave::servidor_salir_del_canal)
        : volver ? std::string_view(guardar(
                       pantalla_.textos.volver, 0,
                       [&] { return con_datos(t(Clave::servidor_volver_a), {canal->nombre}); }, canal->nombre))
                 : std::string_view();
    const Icono icono = en_voz ? Icono::colgar : Icono::ninguno;
    const float ancho = boton_texto.empty() ? 0
                                            : ancho_boton(boton_texto, Estilo::contorneado, icono) -
                                                  px(2 * (medida::margen_contorneado - kMargenSalir));
    const float boton_x = derecha - px(1) - ancho;
    ImGui::SetCursorScreenPos(ImVec2(boton_x, medio - px(14)));
    if (!boton_texto.empty() &&
        boton("##fila_canal", boton_texto, Estilo::contorneado, ImVec2(ancho, px(28)), icono)) {
      agregar(en_voz ? sala_.salir_de_la_voz() : sala_.elegir_voz(canal->id));
    }
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(desde.x, medio - px(4)), ImVec2(desde.x + px(8), medio + px(4)),
                                              tono(en_voz ? color::verde : color::apagado));
    const bool susurro = en_voz && !pantalla_.te_susurra.empty();
    const std::string_view titulo = susurro                     ? std::string_view(pantalla_.te_susurra)
                                    : en_voz && canal != nullptr ? std::string_view(canal->nombre)
                                                                 : t(Clave::servidor_sin_canal_de_voz);
    const float fin = escribir_en(desde.x + px(15), medio, titulo, susurro ? color::naranja : color::texto, Letra::fuerte,
                                  medida::letra, boton_x - desde.x - px(20));
    if (const auto ping = sala_.ping(); en_voz && ping) {
      const std::string& demora = guardar(pantalla_.textos.ping_corto, *ping, [&] {
        return con_datos(t(Clave::servidor_ping_corto), {std::to_string(*ping)});
      });
      if (fin + px(5) + medir(demora, Letra::normal, medida::letra).x <= boton_x - px(5)) {
        escribir_en(fin + px(5), medio, demora, color::apagado);
      }
    }
  }

  void botones_de_audio(ImVec2 desde, float derecha) {
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const float alto = px(29);
    const float medio = desde.y + alto / 2;
    const auto lugar = [&](float x, float ancho, const char* id) {
      ImGui::SetCursorScreenPos(ImVec2(x, desde.y));
      return boton(id, "", Estilo::biselado, ImVec2(ancho, alto));
    };
    const float chico = px(32);
    float x = desde.x;
    for (const bool audio : {false, true}) {
      if (lugar(x, chico, audio ? "##audio" : "##microfono")) {
        silenciar(audio);
      }
      cartel(t(audio ? Clave::servidor_audio : Clave::servidor_microfono));
      const Icono icono = audio ? Icono::auriculares : Icono::microfono;
      const ImVec2 centro(x + chico / 2, medio);
      if ((pantalla_.silencio & (audio ? protocolo::kSilencioAudio : protocolo::kSilencioMicrofono)) != 0) {
        dibujar_icono_tachado(dibujo, icono, centro, px(15), tono(color::rojo));
      } else {
        dibujar_icono(dibujo, icono, centro, px(15), tono(color::texto2));
      }
      x += chico + px(6);
    }
    const auto con_flecha = [&](float desde_x, float ancho, const char* id, const char* flotante, Icono icono,
                                std::string_view texto) {
      if (lugar(desde_x, ancho, id)) {
        ImGui::OpenPopup(flotante);
      }
      dibujar_icono(dibujo, icono, ImVec2(desde_x + px(12), medio), px(15), tono(color::texto2));
      escribir_en(desde_x + px(24), medio, texto, color::texto, Letra::normal, medida::letra, ancho - px(40));
      dibujar_icono(dibujo, Icono::flecha_arriba, ImVec2(desde_x + ancho - px(11), medio), px(11), tono(color::apagado));
    };
    const std::string& volumen = por_ciento(pantalla_.textos.volumen_salida, pantalla_.volumen_salida);
    const float salida = std::max(px(72), px(44) + medir(volumen, Letra::normal, medida::letra).x);
    const float modo = derecha - x - px(6) - salida;
    con_flecha(x, modo, "##modo", "##como_transmitis", pantalla_.por_voz ? Icono::pulso : Icono::teclado,
               pantalla_.por_voz ? t(Clave::servidor_por_voz) : std::string_view(nombre_de_la_tecla()));
    con_flecha(x + modo + px(6), salida, "##salida", "##volumen_salida", Icono::parlante, volumen);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_M, ImGuiInputFlags_RouteGlobal)) {
      silenciar(false);
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D, ImGuiInputFlags_RouteGlobal)) {
      silenciar(true);
    }
    const ImVec2 flotante(desde.x - px(5), desde.y - px(11));
    como_transmitis(flotante);
    volumen_de_salida(flotante);
    pantalla_.ajustando = ImGui::IsPopupOpen("##como_transmitis");
  }

  void silenciar(bool audio) {
    const std::uint8_t ahora = pedido_.silencio.value_or(pantalla_.silencio);
    const bool sin_audio = (ahora & protocolo::kSilencioAudio) != 0;
    if (audio && !sin_audio) {
      pantalla_.microfono_antes = ahora != 0;
    }
    const int todo = protocolo::kSilencioMicrofono | protocolo::kSilencioAudio;
    pedido_.silencio = static_cast<std::uint8_t>(!audio      ? (ahora != 0 ? 0 : protocolo::kSilencioMicrofono)
                                                 : !sin_audio ? todo
                                                 : pantalla_.microfono_antes ? protocolo::kSilencioMicrofono
                                                                             : 0);
  }

  const std::string& por_ciento(TextoGuardado& lugar, int valor) const {
    return guardar(lugar, static_cast<std::uint64_t>(valor),
                   [&] { return con_datos(t(Clave::servidor_por_ciento), {std::to_string(valor)}); });
  }

  bool abrir_flotante(const char* id, ImVec2 abajo_izquierda, float alto, ImVec2 pivote = ImVec2(0, 1)) const {
    ImGui::SetNextWindowPos(abajo_izquierda, ImGuiCond_Always, pivote);
    ImGui::SetNextWindowSize(ImVec2(px(kAnchoFlotante), px(alto)));
    if (!ImGui::BeginPopup(id)) {
      return false;
    }
    const ImVec2 desde = ImGui::GetWindowPos();
    triangulos(*ImGui::GetWindowDrawList(), desde, ImVec2(desde.x + px(kAnchoFlotante), desde.y + px(alto)));
    return true;
  }

  void volumen(const char* id, float abajo, float x, float derecha, Clave etiqueta, Clave nota, int valor,
               std::optional<int>& pedido, TextoGuardado& lugar) {
    escribir_en(x, abajo - px(80), t(etiqueta), color::texto2);
    const std::string& texto = por_ciento(lugar, valor);
    escribir_en(derecha - medir(texto, Letra::negrita, medida::letra).x, abajo - px(80), texto, color::texto,
                Letra::negrita);
    if (const auto nuevo = deslizador(id, ImVec2(x, abajo - px(60)), derecha - x,
                                      static_cast<float>(valor) / cliente::kVolumenMaximo)) {
      pedido = static_cast<int>(std::lround(*nuevo * cliente::kVolumenMaximo));
    }
    pedido_.guardar = pedido_.guardar || ImGui::IsItemDeactivated();
    escribir_envuelto(ImVec2(x, abajo - px(41)), t(nota), color::apagado, derecha - x, medida::letra_chica);
  }

  void como_transmitis(ImVec2 abajo_izquierda) {
    const bool por_voz = pantalla_.por_voz;
    const float alto = por_voz ? kAltoFlotanteVoz : kAltoFlotanteTecla;
    if (!abrir_flotante("##como_transmitis", abajo_izquierda, alto)) {
      return;
    }
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const ImVec2 desde = ImGui::GetWindowPos();
    const float x = desde.x + px(13);
    const float derecha = desde.x + px(kAnchoFlotante - 14);
    escribir_en(x, desde.y + px(20), t(Clave::servidor_como_transmitis), color::texto, Letra::negrita);
    ImGui::SetCursorScreenPos(ImVec2(x, desde.y + px(38)));
    const int como = selector_opciones("##como", {t(Clave::servidor_tecla_para_hablar), t(Clave::servidor_por_voz)},
                                       por_voz ? 1 : 0, ImVec2(derecha - x, px(36)), -1, {});
    if (como >= 0 && (como == 1) != por_voz) {
      pedido_.por_voz = como == 1;
    }
    if (por_voz) {
      constexpr int kSegmentos = 10;
      const float y = desde.y + px(80);
      const float paso = (derecha - x + px(3)) / kSegmentos;
      for (int i = 0; i < kSegmentos; ++i) {
        const float izquierda = x + paso * static_cast<float>(i);
        dibujo.AddRectFilled(ImVec2(izquierda, y), ImVec2(izquierda + paso - px(3), y + px(6)),
                             tono(i < pantalla_.nivel ? color::naranja : color::linea));
      }
      const float marca = x + (derecha - x) * static_cast<float>(pantalla_.sensibilidad) / 100;
      dibujo.AddRectFilled(ImVec2(marca - px(1), y - px(4)), ImVec2(marca + px(1), y + px(10)), tono(color::texto));
      escribir_en(x, desde.y + px(103), t(Clave::servidor_sensibilidad), color::texto2);
      if (const auto nueva = deslizador("##sensibilidad", ImVec2(x, desde.y + px(126)), derecha - x,
                                        static_cast<float>(pantalla_.sensibilidad) / 100)) {
        pedido_.sensibilidad = static_cast<int>(std::lround(*nueva * 100));
      }
      pedido_.guardar = pedido_.guardar || ImGui::IsItemDeactivated();
      escribir_envuelto(ImVec2(x, desde.y + px(140)), t(Clave::servidor_sensibilidad_ayuda), color::apagado,
                        derecha - x, medida::letra_chica);
    } else {
      const float fila = desde.y + px(98);
      escribir_en(x, fila, t(Clave::servidor_tecla), color::texto2);
      if (pantalla_.eligiendo_tecla) {
        escribir_en(x + px(38), fila, t(Clave::servidor_apreta_tecla), color::celeste);
      } else {
        tecla(ImVec2(x + px(38), fila - px(medida::alto_tecla) / 2), nombre_de_la_tecla(), color::elevado);
        const std::string_view cambiar = t(Clave::servidor_cambiar_tecla);
        const float ancho = ancho_boton(cambiar, Estilo::contorneado);
        ImGui::SetCursorScreenPos(ImVec2(derecha - ancho, fila - px(16)));
        if (boton("##cambiar_tecla", cambiar, Estilo::contorneado, ImVec2(ancho, px(32)))) {
          pedido_.elegir_tecla = true;
        }
      }
    }
    volumen("##volumen_microfono", desde.y + px(alto), x, derecha, Clave::servidor_volumen_microfono,
            Clave::servidor_nota_microfono, pantalla_.volumen_microfono, pedido_.volumen_microfono,
            pantalla_.textos.volumen_microfono);
    ImGui::EndPopup();
  }

  void volumen_de_salida(ImVec2 abajo_izquierda) {
    if (!abrir_flotante("##volumen_salida", abajo_izquierda, kAltoFlotanteSalida)) {
      return;
    }
    const ImVec2 desde = ImGui::GetWindowPos();
    volumen("##volumen_salida", desde.y + px(kAltoFlotanteSalida), desde.x + px(13),
            desde.x + px(kAnchoFlotante - 14), Clave::servidor_volumen_salida, Clave::servidor_nota_salida,
            pantalla_.volumen_salida, pedido_.volumen_salida, pantalla_.textos.volumen_salida);
    ImGui::EndPopup();
  }

  const cliente::PersonaGuardada* guardada(std::string_view nombre) const {
    const auto encontrada = std::find_if(pantalla_.personas.begin(), pantalla_.personas.end(),
                                         [nombre](const cliente::PersonaGuardada& persona) { return persona.nombre == nombre; });
    return encontrada == pantalla_.personas.end() ? nullptr : &*encontrada;
  }

  void persona_flotante() {
    const ImVec2 donde(pantalla_.donde_persona.x,
                       std::min(pantalla_.donde_persona.y,
                                ImGui::GetIO().DisplaySize.y - px(kAltoFlotantePersona + 8)));
    if (!abrir_flotante("##persona", donde, kAltoFlotantePersona, ImVec2(0, 0))) {
      return;
    }
    const auto usuario = sala_.usuarios().find(pantalla_.persona);
    if (usuario == sala_.usuarios().end()) {
      cerrar_ventana_emergente();
      ImGui::EndPopup();
      return;
    }
    const std::string& nombre = usuario->second.nombre;
    const cliente::PersonaGuardada* antes = guardada(nombre);
    cliente::PersonaGuardada persona = antes != nullptr ? *antes : cliente::PersonaGuardada{nombre};
    const ImVec2 desde = ImGui::GetWindowPos();
    const float x = desde.x + px(13);
    const float derecha = desde.x + px(kAnchoFlotante - 14);
    const Cara& su_cara = cara(nombre);
    avatar(ImVec2(x, desde.y + px(12)), px(48), su_cara.iniciales, su_cara.color, color::texto, medida::letra, 0);
    escribir_en(x + px(60), desde.y + px(26), nombre, color::texto, Letra::negrita, medida::letra, derecha - x - px(60));
    const auto* canal = sala_.canal(usuario->second.canal);
    escribir_en(x + px(60), desde.y + px(46),
                canal != nullptr ? con_datos(t(Clave::servidor_en_canal), {canal->nombre})
                                 : std::string(t(Clave::servidor_sin_canal_de_voz)),
                color::apagado, Letra::normal, medida::letra_chica, derecha - x - px(60));
    ImGui::GetWindowDrawList()->AddLine(ImVec2(desde.x, desde.y + px(72)),
                                        ImVec2(desde.x + px(kAnchoFlotante), desde.y + px(72)), tono(color::linea));
    escribir_en(x, desde.y + px(92), con_datos(t(Clave::servidor_volumen_de), {nombre}), color::texto2,
                Letra::normal, medida::letra, derecha - x);
    if (const auto nuevo = deslizador("##volumen_persona", ImVec2(x, desde.y + px(113)), derecha - x,
                                      static_cast<float>(persona.volumen) / cliente::kVolumenMaximo)) {
      persona.volumen = static_cast<std::uint8_t>(std::lround(*nuevo * cliente::kVolumenMaximo));
      pedido_.persona = persona;
    }
    pedido_.guardar = pedido_.guardar || ImGui::IsItemDeactivated();
    ImGui::SetCursorScreenPos(ImVec2(x, desde.y + px(128)));
    if (boton("##silenciar_persona",
              t(persona.silenciada ? Clave::servidor_volver_a_escuchar : Clave::servidor_silenciar_para_mi),
              Estilo::contorneado, ImVec2(derecha - x, px(32)))) {
      persona.silenciada = !persona.silenciada;
      pedido_.persona = persona;
      pedido_.guardar = true;
    }
    ImGui::EndPopup();
  }

  bool visible(float y, float alto) const {
    const float arriba = ImGui::GetWindowPos().y;
    return y + alto >= arriba && y <= arriba + ImGui::GetWindowHeight();
  }

  void canales() {
    const ImVec2 origen = ImGui::GetCursorScreenPos();
    const float ancho = ImGui::GetContentRegionAvail().x;
    float y = grupo(origen.x, origen.y, ancho, t(Clave::servidor_canales_texto), "##mas_texto", Dialogo::crear_texto);
    for (const auto& canal : sala_.canales()) {
      if (canal.tipo == TipoCanal::texto) {
        y = fila_texto(origen.x, y, ancho, canal);
      }
    }
    y = grupo(origen.x, y + px(7), ancho, t(Clave::servidor_canales_voz), "##mas_voz", Dialogo::crear_voz);
    const std::vector<const protocolo::UsuarioInfo*> nadie;
    for (const auto& canal : sala_.canales()) {
      if (canal.tipo != TipoCanal::voz) {
        continue;
      }
      y = fila_voz(origen.x, y, ancho, canal);
      const auto& adentro = pantalla_.plegados.count(canal.id) == 0 ? sala_.en_canal(canal.id) : nadie;
      const float alto = px(medida::fila_voz) * static_cast<float>(adentro.size());
      if (!visible(y, alto)) {
        y += alto;
        continue;
      }
      for (const auto* usuario : adentro) {
        y = fila_persona(origen.x, y, ancho, *usuario);
      }
    }
    if (const auto& sin_voz = sala_.en_canal(0); !sin_voz.empty()) {
      const std::string& etiqueta = guardar(pantalla_.textos.sin_voz, sin_voz.size(), [&] {
        return con_datos(t(Clave::servidor_grupo_sin_voz), {std::to_string(sin_voz.size())});
      });
      y = grupo(origen.x, y + px(7), ancho, etiqueta, nullptr, Dialogo::ninguno);
      for (const auto* usuario : sin_voz) {
        y = fila_persona(origen.x - px(16), y, ancho + px(16), *usuario);
      }
    }
    ImGui::SetCursorScreenPos(ImVec2(origen.x, y));
    ImGui::Dummy(ImVec2(1, px(4)));
    persona_flotante();
  }

  float grupo(float x, float y, float ancho, std::string_view etiqueta, const char* id, Dialogo crear) {
    const float alto = px(kAltoGrupo);
    const float medio = y + px(15);
    if (visible(y, alto)) {
      ImDrawList& dibujo = *ImGui::GetWindowDrawList();
      escribir_espaciado(ImVec2(x + px(18), medio - medir(etiqueta, Letra::negrita, medida::letra_mini).y / 2),
                         etiqueta, color::apagado, Letra::negrita, medida::letra_mini, px(1.2f));
      if (sala_.admin() && id != nullptr) {
        const ImVec2 desde(x + ancho - px(11) - px(medida::boton_mas), medio - px(medida::boton_mas) / 2);
        const ImVec2 hasta(desde.x + px(medida::boton_mas), desde.y + px(medida::boton_mas));
        ImGui::SetCursorScreenPos(desde);
        if (ImGui::InvisibleButton(id, ImVec2(hasta.x - desde.x, hasta.y - desde.y), ImGuiButtonFlags_EnableNav)) {
          abrir(crear, 0, "", false);
        }
        const bool encima = ImGui::IsItemHovered();
        punteado(dibujo, desde, hasta, tono(encima ? color::texto : color::apagado));
        dibujar_icono(dibujo, Icono::mas, ImVec2((desde.x + hasta.x) / 2, (desde.y + hasta.y) / 2), px(9),
                      tono(encima ? color::texto : color::texto2));
        cartel(t(crear == Dialogo::crear_texto ? Clave::servidor_nuevo_texto : Clave::servidor_nuevo_voz));
      }
    }
    return y + alto;
  }

  float fila_texto(float x, float y, float ancho, const protocolo::CanalInfo& canal) {
    const float alto = px(medida::fila_texto);
    if (!visible(y, alto)) {
      return y + alto;
    }
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const ImVec2 desde(x + px(10), y);
    const ImVec2 hasta(x + ancho - px(7), y + alto);
    ImGui::SetCursorScreenPos(desde);
    ImGui::PushID(static_cast<int>(canal.id));
    if (ImGui::InvisibleButton("##texto", ImVec2(hasta.x - desde.x, alto), ImGuiButtonFlags_EnableNav)) {
      agregar(sala_.elegir_texto(canal.id));
      pantalla_.enfocar_mensaje = true;
    }
    const bool encima = ImGui::IsItemHovered();
    menu_de_canal(canal);
    ImGui::PopID();
    const bool elegido = sala_.mirando() == canal.id;
    if (elegido || encima) {
      dibujo.AddRectFilled(desde, hasta, tono(color::seleccion));
    }
    if (elegido) {
      dibujo.AddRectFilled(desde, ImVec2(desde.x + px(3), hasta.y), tono(color::claro));
    }
    const float medio = y + alto / 2;
    dibujar_icono(dibujo, Icono::numeral, ImVec2(x + px(25), medio), px(11), tono(color::apagado));
    const bool apagado = callado(canal.id);
    const std::uint32_t nuevos = apagado ? 0 : sala_.nuevos(canal.id);
    float derecha = hasta.x - px(8);
    if (nuevos > 0) {
      derecha -= contador_nuevos(ImVec2(derecha, medio), nuevos) + px(9);
    }
    if (apagado) {
      dibujar_icono_tachado(dibujo, Icono::campana, ImVec2(derecha - px(6), medio), px(12), tono(color::apagado));
      derecha -= px(20);
    }
    if (canal.solo_admins) {
      dibujar_icono(dibujo, Icono::candado, ImVec2(derecha - px(6), medio), px(12), tono(color::apagado));
      derecha -= px(20);
    }
    escribir_en(x + px(40), medio, canal.nombre,
                apagado && !elegido ? color::apagado : nuevos > 0 || elegido ? color::texto : color::texto2,
                nuevos > 0 ? Letra::fuerte : Letra::normal, medida::letra, derecha - x - px(40));
    return y + alto;
  }

  float fila_voz(float x, float y, float ancho, const protocolo::CanalInfo& canal) {
    const float alto = px(medida::fila_voz);
    if (!visible(y, alto)) {
      return y + alto;
    }
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const ImVec2 desde(x + px(10), y);
    const ImVec2 hasta(x + ancho - px(7), y + alto);
    const bool plegado = pantalla_.plegados.count(canal.id) != 0;
    const float flecha = px(26);
    ImGui::PushID(static_cast<int>(canal.id));
    ImGui::SetCursorScreenPos(desde);
    if (ImGui::InvisibleButton("##plegar", ImVec2(flecha, alto), ImGuiButtonFlags_EnableNav) &&
        pantalla_.plegados.erase(canal.id) == 0) {
      pantalla_.plegados.insert(canal.id);
    }
    bool encima = ImGui::IsItemHovered();
    ImGui::SetCursorScreenPos(ImVec2(desde.x + flecha, desde.y));
    if (ImGui::InvisibleButton("##voz", ImVec2(hasta.x - desde.x - flecha, alto), ImGuiButtonFlags_EnableNav)) {
      agregar(sala_.elegir_voz(canal.id));
    }
    encima = encima || ImGui::IsItemHovered();
    menu_de_canal(canal);
    ImGui::PopID();
    const bool aca = canal.id == sala_.tu_canal();
    if (aca) {
      dibujo.AddRectFilled(desde, hasta, tono(color::elevado));
      dibujo.AddRectFilled(desde, ImVec2(desde.x + px(3), hasta.y), tono(color::claro));
    } else if (encima) {
      dibujo.AddRectFilled(desde, hasta, tono(color::seleccion));
    }
    const float medio = y + alto / 2;
    dibujar_icono(dibujo, plegado ? Icono::flecha_derecha : Icono::flecha_abajo, ImVec2(x + px(24), medio), px(11),
                  tono(color::texto2));
    const std::string cuantos = personas(canal.id);
    float derecha = hasta.x - px(8) - medir(cuantos, Letra::normal, medida::letra).x;
    escribir_en(derecha, medio, cuantos, color::texto2);
    if (callado(canal.id)) {
      dibujar_icono_tachado(dibujo, Icono::campana, ImVec2(derecha - px(12), medio), px(12), tono(color::apagado));
      derecha -= px(20);
    }
    if (aca) {
      const std::string_view estas = t(Clave::servidor_estas_aca);
      derecha -= px(7) + medir(estas, Letra::normal, medida::letra).x;
      escribir_en(derecha, medio, estas, color::texto2);
    }
    escribir_en(x + px(40), medio, canal.nombre, color::texto, Letra::fuerte, medida::letra, derecha - x - px(48));
    return y + alto;
  }

  float fila_persona(float x, float y, float ancho, const protocolo::UsuarioInfo& usuario) {
    const float alto = px(medida::fila_voz);
    if (!visible(y, alto)) {
      return y + alto;
    }
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const bool yo = usuario.id == sala_.tu_id();
    if (!yo) {
      ImGui::SetCursorScreenPos(ImVec2(x, y));
      ImGui::PushID(static_cast<int>(usuario.id));
      const bool tocada = ImGui::InvisibleButton("##persona", ImVec2(ancho, alto));
      menu_de_persona(usuario);
      ImGui::PopID();
      if (tocada) {
        pantalla_.persona = usuario.id;
        pantalla_.donde_persona = ImVec2(x + ancho - px(6), y - px(13));
        ImGui::OpenPopup("##persona");
      }
    }
    const bool habla = yo ? pantalla_.transmitiendo || pantalla_.susurrando != 0
                          : std::find(pantalla_.hablando.begin(), pantalla_.hablando.end(), usuario.id) !=
                                pantalla_.hablando.end();
    const ImU32 color_voz = yo ? color::naranja : color::celeste;
    const float medio = y + alto / 2;
    const Cara& su_cara = cara(usuario.nombre);
    avatar(ImVec2(x + px(38), medio - px(medida::avatar_lista) / 2), px(medida::avatar_lista), su_cara.iniciales,
           su_cara.color, color::texto, medida::letra_mini, habla ? color_voz : 0);
    float icono = x + ancho - px(23);
    if (const auto* persona = yo ? nullptr : guardada(usuario.nombre); persona != nullptr && persona->silenciada) {
      dibujar_icono_tachado(dibujo, Icono::parlante, ImVec2(icono, medio), px(14), tono(color::apagado));
      icono -= px(20);
    }
    const std::uint8_t silencio = yo ? pantalla_.silencio : usuario.silencio;
    if (silencio != 0) {
      dibujar_icono_tachado(dibujo,
                            (silencio & protocolo::kSilencioAudio) != 0 ? Icono::auriculares : Icono::microfono,
                            ImVec2(icono, medio), px(14), tono(yo ? color::rojo : color::apagado));
    } else if (habla) {
      dibujar_icono(dibujo, Icono::voz, ImVec2(icono, medio), px(14), tono(color_voz));
    }
    const std::string_view nombre = yo ? t(Clave::servidor_vos) : std::string_view(usuario.nombre);
    escribir_en(x + px(74), medio, nombre, color::texto2, Letra::normal, medida::letra, icono - x - px(86));
    return y + alto;
  }

  void menu_de_persona(const protocolo::UsuarioInfo& usuario) {
    if (!sala_.dueno() || usuario.rol == protocolo::Rol::dueno || !ImGui::BeginPopupContextItem("##rol")) {
      return;
    }
    const bool es_admin = usuario.rol == protocolo::Rol::admin;
    if (ImGui::MenuItem(std::string(t(es_admin ? Clave::servidor_sacar_admin : Clave::servidor_hacer_admin)).c_str())) {
      if (es_admin) {
        pedido_.ordenes.emplace_back(protocolo::NombrarAdmin{usuario.id, false});
      } else {
        abrir(Dialogo::admin, usuario.id, usuario.nombre, false);
      }
    }
    if (ImGui::MenuItem(con_datos(t(Clave::servidor_permitir_segundo_paso), {usuario.nombre}).c_str())) {
      pedido_.ordenes.emplace_back(protocolo::PermitirSegundoPaso{usuario.id});
    }
    ImGui::EndPopup();
  }

  void chat() {
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const float izquierda = px(medida::ancho_lateral);
    const float arriba = px(medida::alto_barra) + 1;
    const float abajo = alto_ - px(medida::alto_estado);
    dibujo.AddRectFilled(ImVec2(izquierda, arriba), ImVec2(ancho_, abajo), tono(color::fondo));
    const float lado = px(medida::triangulo);
    dibujo.AddTriangleFilled(ImVec2(izquierda, arriba), ImVec2(izquierda + lado, arriba),
                             ImVec2(izquierda, arriba + lado), tono(color::triangulo));
    cabecera(ImVec2(izquierda + px(6), arriba + px(6)), ImVec2(ancho_ - px(6), arriba + px(kAltoCabecera) - px(6)));
    dibujo.AddRectFilled(ImVec2(izquierda, arriba + px(kAltoCabecera)), ImVec2(ancho_, arriba + px(kAltoCabecera) + 1),
                         tono(color::campo_chat));
    mensajes(ImVec2(izquierda, arriba + px(kAltoCabecera) + 1), ImVec2(ancho_, abajo - px(kAltoAbajo)));
    if (sala_.chat().canal == 0 && std::none_of(sala_.canales().begin(), sala_.canales().end(),
                                                 [](const auto& canal) { return canal.tipo == TipoCanal::texto; })) {
      const std::string_view aviso = t(Clave::servidor_sin_canales_texto);
      escribir_en((izquierda + ancho_ - medir(aviso, Letra::normal, medida::letra).x) / 2,
                  (arriba + px(kAltoCabecera) + abajo - px(kAltoAbajo)) / 2, aviso, color::texto2);
    }
    escribir_mensaje(izquierda, abajo - px(kAltoAbajo) + px(14));
  }

  void cabecera(ImVec2 desde, ImVec2 hasta) {
    marco_cabecera(desde, hasta);
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const auto* canal = sala_.canal(sala_.chat().canal);
    if (canal == nullptr) {
      return;
    }
    const bool es_texto = canal->tipo == TipoCanal::texto;
    const float medio = (desde.y + hasta.y) / 2;
    float x = desde.x + px(12);
    if (es_texto) {
      dibujar_icono(dibujo, Icono::numeral, ImVec2(x + px(5), medio), px(12), tono(color::apagado));
      x += px(19);
    }
    x = escribir_en(x, medio, canal->nombre, color::texto, Letra::fuerte, medida::letra_bloque) + px(9);
    const auto* voz = sala_.canal(sala_.tu_canal());
    const std::string_view donde = es_texto && voz != nullptr ? std::string_view(voz->nombre) : std::string_view();
    const std::size_t cuantos = sala_.en_canal(canal->id).size();
    const std::string& subtitulo = guardar(
        pantalla_.textos.subtitulo, es_texto ? UINT64_MAX - 1 : cuantos,
        [&] {
          return es_texto && voz == nullptr ? std::string(t(Clave::servidor_canal_texto_sin_voz))
                 : es_texto                 ? con_datos(t(Clave::servidor_canal_texto), {donde})
                 : cuantos == 1             ? std::string(t(Clave::servidor_chat_voz_una))
                                            : con_datos(t(Clave::servidor_chat_voz), {std::to_string(cuantos)});
        },
        donde);
    const float boton_panel = hasta.x - px(40);
    const float fin_subtitulo = es_texto ? boton_panel : boton_panel - px(220);
    escribir_en(x, medio, subtitulo, color::apagado, Letra::normal, medida::letra, fin_subtitulo - x - px(8));
    ImGui::SetCursorScreenPos(ImVec2(boton_panel, medio - px(14)));
    apagado(t(Clave::servidor_pronto), [&] {
      ImGui::InvisibleButton("##panel", ImVec2(px(28), px(28)));
      dibujar_icono(dibujo, Icono::panel, ImVec2(boton_panel + px(14), medio), px(15), tono(color::texto2));
    });
    if (!es_texto) {
      compartir(ImVec2(boton_panel - px(8), medio));
    }
  }

  void compartir(ImVec2 derecha) {
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const std::string_view etiqueta = t(Clave::servidor_compartir);
    const std::string_view pronto = t(Clave::servidor_chip_pronto);
    const float ancho = px(16 + 15 + 8) + medir(etiqueta, Letra::normal, medida::letra).x + px(8) + ancho_chip(pronto) +
                        px(10);
    const ImVec2 desde(derecha.x - ancho, derecha.y - px(14));
    const ImVec2 hasta(derecha.x, derecha.y + px(14));
    ImGui::SetCursorScreenPos(desde);
    apagado(llega_en("12"), [&] {
      ImGui::InvisibleButton("##compartir", ImVec2(ancho, hasta.y - desde.y));
      dibujo.AddRectFilled(desde, hasta, tono(color::chip), px(4));
      dibujar_icono(dibujo, Icono::pantalla, ImVec2(desde.x + px(16 + 7), derecha.y), px(15), tono(color::texto2));
      const float x = escribir_en(desde.x + px(16 + 15 + 8), derecha.y, etiqueta, color::texto2) + px(8);
      chip(ImVec2(x, derecha.y - medir(pronto, Letra::negrita, medida::letra_mini).y / 2 - px(2)), pronto);
    });
  }

  std::string_view dia(std::uint32_t cual, std::uint64_t hora_ms) const {
    if (cual == pantalla_.hoy || cual == pantalla_.ayer) {
      return t(cual == pantalla_.hoy ? Clave::servidor_hoy : Clave::servidor_ayer);
    }
    if (pantalla_.fechas.size() >= kTopeFechas && pantalla_.fechas.count(cual) == 0) {
      pantalla_.fechas.clear();
    }
    std::string& fecha = pantalla_.fechas[cual];
    if (fecha.empty()) {
      fecha = cliente::fecha_local(hora_ms);
    }
    return fecha;
  }

  void pedir(std::optional<cliente::Orden> orden) {
    if (orden) {
      pedido_.ordenes.push_back(std::move(*orden));
    }
  }

  void mensajes(ImVec2 desde, ImVec2 hasta) {
    const cliente::Chat& chat = sala_.chat();
    ImGui::SetCursorScreenPos(desde);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, px(medida::barra_lista));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, color::borde_contorneado);
    ImGui::BeginChild("##mensajes", ImVec2(hasta.x - desde.x, hasta.y - desde.y), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoNavInputs);
    const float ancho_texto = ImGui::GetWindowWidth() - px(medida::barra_lista + kMargenChat + kSangria + 24);
    const bool abajo = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - px(2);
    const bool seguir = pantalla_.alturas.canal != chat.canal || (abajo && pantalla_.alturas.al_final);
    const float corrido = actualizar(pantalla_.alturas, chat, ancho_texto);
    pantalla_.alturas.al_final = !chat.hay_nuevos;
    float scroll = ImGui::GetScrollY();
    if (corrido != 0 && !seguir) {
      scroll = std::max(0.0f, scroll + corrido);
      ImGui::SetScrollY(scroll);
    }
    const Alturas& alturas = pantalla_.alturas;
    const float vista = ImGui::GetWindowHeight();
    const auto propias = chat.hay_nuevos ? std::vector<const cliente::VistaDeArchivo*>() : pendientes(chat);
    const float alto_propia = px(24) + px(kAltoTarjeta) + px(11);
    const float total = px(kArribaMensajes) + alturas.desde.back() + static_cast<float>(propias.size()) * alto_propia +
                        px(chat.hay_nuevos ? kArribaMensajes : 8);
    if (seguir) {
      scroll = std::max(0.0f, total - vista);
      ImGui::SetScrollY(scroll);
    }
    const float corrimiento = std::max(0.0f, vista - total);
    const float base = ImGui::GetWindowPos().y - scroll + corrimiento + px(kArribaMensajes);
    const float x = ImGui::GetWindowPos().x + px(kMargenChat);
    if (chat.pidiendo) {
      const bool nuevos = chat.pedido.sentido == protocolo::Sentido::nuevos;
      escribir(ImVec2(x, nuevos ? base + alturas.desde.back() + px(6) : base - px(kArribaMensajes) + px(6)),
               t(nuevos ? Clave::servidor_cargando_nuevos : Clave::servidor_cargando), color::apagado, Letra::normal,
               medida::letra_chica);
    }
    const float tope = ImGui::GetWindowPos().y + vista;
    auto primero = std::upper_bound(alturas.desde.begin(), alturas.desde.end(), ImGui::GetWindowPos().y - base);
    std::size_t i = primero == alturas.desde.begin() ? 0 : static_cast<std::size_t>(primero - alturas.desde.begin()) - 1;
    sala_.a_la_vista(seguir || i >= chat.mensajes.size() ? 0 : chat.mensajes[i].id);
    for (; i < chat.mensajes.size() && base + alturas.desde[i] < tope; ++i) {
      mensaje(chat, i, x, base + alturas.desde[i], ancho_texto);
    }
    for (std::size_t k = 0; k < propias.size(); ++k) {
      const float y = base + alturas.desde.back() + static_cast<float>(k) * alto_propia;
      if (y < tope && y + alto_propia > ImGui::GetWindowPos().y) {
        pendiente(*propias[k], x, y);
      }
    }
    ImGui::SetCursorPos(ImVec2(0, corrimiento + total - 1));
    ImGui::Dummy(ImVec2(1, 1));
    if ((corrimiento > 0 || !abajo) && scroll <= 0 && chat.hay_mas) {
      pedir(sala_.pedir_mas_viejos());
    }
    if ((corrimiento > 0 || abajo) && chat.hay_nuevos) {
      pedir(sala_.pedir_mas_nuevos());
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
  }

  void mensaje(const cliente::Chat& chat, std::size_t i, float x, float y, float ancho_texto) {
    const Alturas& alturas = pantalla_.alturas;
    const cliente::MensajeDeChat& guardado = chat.mensajes[i];
    if (alturas.nuevo_dia[i]) {
      escribir(ImVec2(x, y + px(8)), dia(alturas.dias[i], guardado.hora_ms), color::apagado, Letra::normal,
               medida::letra_chica);
      y += px(kAltoDia);
    }
    const std::string& autor = chat.autor(guardado);
    const Cara& su_cara = cara(autor);
    avatar(ImVec2(x, y), px(medida::avatar_chat), su_cara.iniciales, su_cara.color, color::texto, medida::letra_mini);
    const float texto_x = x + px(kSangria);
    const float fin = escribir_en(texto_x, y + px(9), autor == mi_nombre_ ? t(Clave::servidor_vos) : autor,
                                  color::texto, Letra::fuerte);
    escribir_en(fin + px(8), y + px(9), alturas.horas[i], color::apagado);
    const float alto_texto = guardado.texto.empty() ? 0.0f : alto_envuelto(guardado.texto, ancho_texto);
    if (!guardado.texto.empty()) {
      escribir_envuelto(ImVec2(texto_x, y + px(20)), guardado.texto, color::texto, ancho_texto);
    }
    if (!guardado.adjunto) {
      return;
    }
    const ImVec2 donde(texto_x, y + px(20) + alto_texto + (guardado.texto.empty() ? px(4) : px(8)));
    const cliente::VistaDeArchivo* vista = vista_de(guardado.adjunto->id);
    if (vista == nullptr) {
      const auto marca = protocolo::marca_para_mostrar(guardado.adjunto->marca);
      if ((protocolo::esta_publicado(marca) || marca == protocolo::EstadoArchivo::ya_no_esta ||
           marca == protocolo::EstadoArchivo::por_borrar) &&
          pantalla_.comprobados.count(guardado.adjunto->id) == 0) {
        if (pantalla_.comprobados.size() >= kTopeComprobados) {
          pantalla_.comprobados.clear();
        }
        pantalla_.comprobados.insert(guardado.adjunto->id);
        pedido_.comprobar.push_back(*guardado.adjunto);
      }
    }
    const Tarjeta datos = tarjeta_de(pantalla_.idioma, &*guardado.adjunto, vista);
    ImGui::PushID(static_cast<int>(i));
    const Boton tocado = tarjeta(donde, "##archivo", guardado.adjunto->nombre, datos);
    ImGui::PopID();
    if (tocado == Boton::descargar) {
      pedido_.bajar = std::make_pair(*guardado.adjunto, chat.canal);
    } else if ((tocado == Boton::cancelar || tocado == Boton::quitar) && vista != nullptr) {
      pedido_.cancelar = vista->id;
    } else if (tocado == Boton::mostrar) {
      pedido_.mostrar = datos.ruta;
    }
  }

  const cliente::VistaDeArchivo* vista_de(const protocolo::IdArchivo& archivo) const {
    const cliente::VistaDeArchivo* motor = nullptr;
    for (const cliente::VistaDeArchivo& vista : pantalla_.archivos) {
      if (vista.archivo && *vista.archivo == archivo) {
        motor = &vista;
      }
    }
    if (motor != nullptr && (motor->subida || motor->fase != cliente::Fase::lista)) {
      return motor;
    }
    for (const cliente::VistaDeArchivo& vista : pantalla_.recordados) {
      if (vista.archivo && *vista.archivo == archivo) {
        return &vista;
      }
    }
    return motor;
  }

  std::vector<const cliente::VistaDeArchivo*> pendientes(const cliente::Chat& chat) const {
    std::vector<const cliente::VistaDeArchivo*> lista;
    for (const cliente::VistaDeArchivo& vista : pantalla_.archivos) {
      if (!vista.subida || vista.canal != chat.canal || vista.fase == cliente::Fase::lista) {
        continue;
      }
      const bool en_el_chat =
          vista.archivo && std::any_of(chat.mensajes.begin(), chat.mensajes.end(), [&vista](const auto& mensaje) {
            return mensaje.adjunto && mensaje.adjunto->id == *vista.archivo;
          });
      if (!en_el_chat) {
        lista.push_back(&vista);
      }
    }
    return lista;
  }

  void pendiente(const cliente::VistaDeArchivo& vista, float x, float y) {
    avatar(ImVec2(x, y), px(medida::avatar_chat), iniciales(mi_nombre_), color::avatar_propio, color::texto,
           medida::letra_mini);
    escribir_en(x + px(kSangria), y + px(9), t(Clave::servidor_vos), color::texto, Letra::fuerte);
    ImGui::PushID(static_cast<int>(vista.id));
    const Boton tocado =
        tarjeta(ImVec2(x + px(kSangria), y + px(24)), "##pendiente", vista.nombre, tarjeta_de(pantalla_.idioma, nullptr, &vista));
    ImGui::PopID();
    if (tocado == Boton::cancelar || tocado == Boton::quitar) {
      pedido_.cancelar = vista.id;
    }
  }

  Boton tarjeta(ImVec2 desde, const char* id, std::string_view nombre, const Tarjeta& datos) {
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const ImVec2 hasta(desde.x + px(kAnchoTarjeta), desde.y + px(kAltoTarjeta));
    dibujo.AddRectFilled(desde, hasta, tono(color::panel));
    dibujo.AddRect(desde, hasta, tono(color::linea));
    dibujo.AddRectFilled(ImVec2(desde.x + px(9), desde.y + px(11)), ImVec2(desde.x + px(41), desde.y + px(43)),
                         tono(color::elevado));
    dibujar_icono(dibujo, Icono::archivo, ImVec2(desde.x + px(25), desde.y + px(27)), px(medida::icono),
                  tono(color::texto2));
    const std::string_view texto_boton = datos.boton == Boton::descargar ? t(Clave::tarjeta_descargar)
                                         : datos.boton == Boton::cancelar ? t(Clave::tarjeta_cancelar)
                                         : datos.boton == Boton::mostrar  ? t(Clave::tarjeta_mostrar)
                                         : datos.boton == Boton::quitar   ? t(Clave::tarjeta_quitar)
                                                                          : std::string_view();
    const bool hay_boton = datos.boton != Boton::ninguno;
    const float ancho_del_boton = hay_boton ? ancho_boton(texto_boton, Estilo::esquineros) : 0.0f;
    const float derecha = hasta.x - px(8) - ancho_del_boton - (hay_boton ? px(8) : 0.0f);
    std::string extension = tipos::extension_final(nombre);
    for (char& letra : extension) {
      if (letra >= 'a' && letra <= 'z') {
        letra = static_cast<char>(letra - 'a' + 'A');
      }
    }
    const std::string etiqueta =
        tipos::es_peligroso(nombre) ? con_datos(t(Clave::tarjeta_programa), {extension}) : extension;
    const float lugar_chip = etiqueta.empty() ? 0.0f : ancho_chip(etiqueta) + px(8);
    const float x = desde.x + px(52);
    const float medio_nombre = desde.y + px(19);
    const std::string visible =
        cortar_al_medio(nombre, std::max(0.0f, derecha - x - lugar_chip), Letra::fuerte, medida::letra);
    const float fin = escribir_en(x, medio_nombre, visible, color::texto, Letra::fuerte);
    if (!etiqueta.empty()) {
      chip(ImVec2(fin + px(8), medio_nombre - medir(etiqueta, Letra::negrita, medida::letra_mini).y / 2 - px(2)),
           etiqueta);
    }
    if (!datos.ruta.empty()) {
      ImGui::SetCursorScreenPos(ImVec2(x, desde.y + px(8)));
      ImGui::PushID(id);
      const bool tocado = ImGui::InvisibleButton("##nombre", ImVec2(std::max(px(1), fin - x), px(22)));
      ImGui::PopID();
      const bool peligroso = tocado && cliente::es_peligroso_en_windows(datos.ruta);
      if (tocado && (peligroso || datos.sin_marca || datos.sin_huella)) {
        pantalla_.por_abrir = datos.ruta;
        pantalla_.por_abrir_sin_huella = datos.sin_huella;
        pantalla_.por_abrir_sin_marca = !peligroso && datos.sin_marca;
        pantalla_.por_abrir_cambio = false;
      } else if (tocado) {
        pedido_.abrir = datos.ruta;
      }
    }
    escribir_en(x, desde.y + px(37), datos.detalle, datos.color, Letra::normal, medida::letra_chica,
                std::max(0.0f, derecha - x));
    if (datos.avance) {
      const float y = desde.y + px(47);
      dibujo.AddRectFilled(ImVec2(x, y), ImVec2(derecha, y + px(3)), tono(color::linea));
      dibujo.AddRectFilled(ImVec2(x, y), ImVec2(x + std::clamp(*datos.avance, 0.0f, 1.0f) * (derecha - x), y + px(3)),
                           tono(color::celeste));
    }
    if (!hay_boton) {
      return Boton::ninguno;
    }
    ImGui::SetCursorScreenPos(ImVec2(hasta.x - px(8) - ancho_del_boton, desde.y + px(8)));
    ImGui::PushID(id);
    const bool apretado =
        boton("##accion", texto_boton, Estilo::esquineros, ImVec2(ancho_del_boton, px(medida::alto_esquineros)));
    ImGui::PopID();
    return apretado ? datos.boton : Boton::ninguno;
  }

  void peligroso() {
    if (pantalla_.por_abrir.empty()) {
      return;
    }
    if (!ImGui::IsPopupOpen("##peligroso")) {
      ImGui::OpenPopup("##peligroso");
    }
    const Clave clave_titulo = pantalla_.por_abrir_cambio       ? Clave::archivo_cambio_titulo
                               : pantalla_.por_abrir_sin_huella ? Clave::archivo_sin_huella_titulo
                               : pantalla_.por_abrir_sin_marca  ? Clave::archivo_sin_marca_titulo
                                                                : Clave::archivo_peligroso_titulo;
    const std::string nombre = cliente::nombre_de_ruta(pantalla_.por_abrir);
    std::string cuerpo;
    if (pantalla_.por_abrir_cambio) {
      cuerpo = con_datos(t(Clave::archivo_cambio_texto), {nombre});
    } else if (pantalla_.por_abrir_sin_huella) {
      cuerpo = con_datos(t(Clave::archivo_sin_huella_texto), {nombre}) + " ";
      if (cliente::es_peligroso_en_windows(pantalla_.por_abrir)) {
        cuerpo += con_datos(t(Clave::archivo_peligroso_texto), {nombre});
      } else if (pantalla_.por_abrir_sin_marca) {
        cuerpo += con_datos(t(Clave::archivo_sin_marca_texto), {nombre});
      } else {
        cuerpo += std::string(t(Clave::archivo_confiar));
      }
    } else if (pantalla_.por_abrir_sin_marca) {
      cuerpo = con_datos(t(Clave::archivo_sin_marca_texto), {nombre});
    } else {
      cuerpo = con_datos(t(Clave::archivo_peligroso_texto), {nombre});
    }
    const float ancho = px(420);
    const float interior = ancho - px(40);
    const float alto = px(20) + px(36) + alto_envuelto(cuerpo, interior) + px(20) + px(medida::alto_principal) + px(20);
    ImGui::SetNextWindowPos(ImVec2(ancho_ / 2, alto_ / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ancho, alto));
    if (!ImGui::BeginPopupModal("##peligroso", nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoScrollbar)) {
      return;
    }
    const ImVec2 desde = ImGui::GetWindowPos();
    triangulos(*ImGui::GetWindowDrawList(), desde, ImVec2(desde.x + ancho, desde.y + alto));
    const float x = desde.x + px(20);
    escribir_cortado(ImVec2(x, desde.y + px(20)), interior, t(clave_titulo), color::texto, Letra::titulo,
                     medida::letra_tarjeta);
    escribir_envuelto(ImVec2(x, desde.y + px(56)), cuerpo, color::texto2, interior);
    const float alto_boton = px(medida::alto_principal);
    const float pie = desde.y + alto - px(20) - alto_boton;
    bool abrir = false;
    bool cancelar = false;
    if (pantalla_.por_abrir_cambio) {
      const std::string_view entendido = t(Clave::seguridad_entendido);
      const float ancho_entendido = ancho_boton(entendido, Estilo::principal);
      ImGui::SetCursorScreenPos(ImVec2(desde.x + ancho - px(20) - ancho_entendido, pie));
      cancelar = boton("##cambio_entendido", entendido, Estilo::principal, ImVec2(ancho_entendido, alto_boton)) ||
                 ImGui::IsKeyPressed(ImGuiKey_Escape);
    } else {
      const float ancho_abrir = ancho_boton(t(Clave::archivo_abrir), Estilo::principal);
      const float ancho_cancelar = ancho_boton(t(Clave::inicio_cancelar), Estilo::contorneado);
      const float x_cancelar = desde.x + ancho - px(20) - ancho_cancelar;
      ImGui::SetCursorScreenPos(ImVec2(x_cancelar - px(10) - ancho_abrir, pie));
      abrir = boton("##peligroso_abrir", t(Clave::archivo_abrir), Estilo::principal, ImVec2(ancho_abrir, alto_boton));
      ImGui::SetCursorScreenPos(ImVec2(x_cancelar, pie));
      cancelar = boton("##peligroso_cancelar", t(Clave::inicio_cancelar), Estilo::contorneado,
                       ImVec2(ancho_cancelar, alto_boton)) ||
                 ImGui::IsKeyPressed(ImGuiKey_Escape);
    }
    if (abrir) {
      pedido_.abrir = pantalla_.por_abrir;
      pedido_.abrir_sin_huella = pantalla_.por_abrir_sin_huella;
    }
    if (abrir || cancelar) {
      cerrar_ventana_emergente();
      pantalla_.por_abrir.clear();
      pantalla_.por_abrir_sin_marca = false;
      pantalla_.por_abrir_sin_huella = false;
      pantalla_.por_abrir_cambio = false;
    }
    ImGui::EndPopup();
  }

  void escribir_mensaje(float izquierda, float y) {
    const auto* canal = sala_.canal(sala_.chat().canal);
    const std::string_view nombre = canal != nullptr ? std::string_view(canal->nombre) : std::string_view();
    const bool puede = sala_.puede_escribir();
    const float alto = px(medida::alto_campo_chat);
    ImGui::SetCursorScreenPos(ImVec2(izquierda + px(14), y));
    ImGui::BeginDisabled(!puede || canal == nullptr || pantalla_.tamano_maximo == 0);
    if (boton("##clip", "", Estilo::contorneado, ImVec2(px(38), alto), Icono::clip)) {
      pedido_.elegir_archivo = true;
    }
    ImGui::EndDisabled();
    const float enviar_ancho = px(44);
    const float campo_desde = izquierda + px(60);
    const float campo_hasta = ancho_ - px(14) - enviar_ancho - px(8);
    const Clave cual = !puede                                                 ? Clave::servidor_solo_admins
                       : canal != nullptr && canal->tipo == TipoCanal::texto ? Clave::servidor_escribi_texto
                                                                             : Clave::servidor_escribi_voz;
    const std::string& pista = guardar(
        pantalla_.textos.pista, canal == nullptr ? UINT64_MAX - 1 : static_cast<std::uint64_t>(cual),
        [&] { return canal == nullptr ? std::string() : con_datos(t(cual), {nombre}); }, nombre);
    ImGui::BeginDisabled(!puede);
    ImGui::SetCursorScreenPos(ImVec2(campo_desde, y));
    if (pantalla_.enfocar_mensaje && puede) {
      ImGui::SetKeyboardFocusHere();
      pantalla_.enfocar_mensaje = false;
    }
    bool enviar = campo("##mensaje", pista, pantalla_.mensaje, ImVec2(campo_hasta - campo_desde, alto),
                        Icono::ninguno, ImGuiInputTextFlags_EnterReturnsTrue, color::campo_chat);
    ImGui::SetCursorScreenPos(ImVec2(ancho_ - px(14) - enviar_ancho, y));
    enviar = boton("##enviar", "", Estilo::principal, ImVec2(enviar_ancho, alto + 1), Icono::enviar) || enviar;
    ImGui::EndDisabled();
    if (enviar && puede) {
      if (auto orden = sala_.enviar(std::string(pantalla_.mensaje.data()))) {
        pedido_.ordenes.push_back(std::move(*orden));
        std::fill(pantalla_.mensaje.begin(), pantalla_.mensaje.end(), '\0');
        if (auto ultimo = sala_.ir_a_lo_ultimo()) {
          pedido_.ordenes.push_back(std::move(*ultimo));
          pantalla_.alturas = Alturas{};
        }
      }
      pantalla_.enfocar_mensaje = true;
    }
    const float nota = y + alto + px(15);
    if (sala_.negado()) {
      escribir_en(izquierda + px(14), nota, cliente::explicar(pantalla_.idioma, sala_.negado()->motivo), color::rojo,
                  Letra::normal, medida::letra_chica);
      return;
    }
    const std::string_view pronto = t(Clave::servidor_chip_pronto);
    chip(ImVec2(izquierda + px(14), nota - medir(pronto, Letra::negrita, medida::letra_mini).y / 2 - px(2)), pronto);
    const float x = izquierda + px(22) + ancho_chip(pronto);
    escribir_en(x, nota, t(Clave::servidor_nota_gifs), color::apagado, Letra::normal, medida::letra_chica,
                ancho_ - px(14) - x);
  }

  void estado() {
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const float arriba = alto_ - px(medida::alto_estado);
    dibujo.AddRectFilled(ImVec2(0, arriba), ImVec2(ancho_, alto_), tono(color::panel));
    dibujo.AddRectFilled(ImVec2(0, arriba), ImVec2(ancho_, arriba + 1), tono(color::borde_oscuro));
    const float medio = arriba + px(medida::alto_estado) / 2;
    dibujo.AddRectFilled(ImVec2(px(12), medio - px(4.5f)), ImVec2(px(21), medio + px(4.5f)), tono(color::verde));
    float x = escribir_en(px(27), medio, t(Clave::servidor_conectado), color::texto) + px(24);
    x = escribir_en(x, medio, pantalla_.direccion, color::texto2) + px(pantalla_.por_relay ? 8.0f : 24.0f);
    if (pantalla_.por_relay) {
      x = escribir_en(x, medio, t(Clave::servidor_por_relay), color::apagado) + px(24);
    }
    const std::string& ping = guardar(pantalla_.textos.ping, sala_.ping() ? *sala_.ping() : 1ull << 32, [&] {
      return sala_.ping() ? con_datos(t(Clave::servidor_ping), {std::to_string(*sala_.ping())})
                          : std::string(t(Clave::servidor_sin_ping));
    });
    x = escribir_en(x, medio, ping, color::texto2) + px(8);
    grafico(ImVec2(x, medio - px(7)));
    ImGui::SetCursorScreenPos(ImVec2(x - px(4), arriba));
    if (ImGui::InvisibleButton("##grafico", ImVec2(px(72), px(medida::alto_estado)), ImGuiButtonFlags_EnableNav)) {
      ImGui::OpenPopup("##diagnostico");
    }
    cartel(t(Clave::servidor_ver_diagnostico));
    diagnostico(ImVec2(x, arriba - px(6)));
    x += px(64 + 8);
    x = escribir_en(x, medio,
                    guardar(pantalla_.textos.perdidos, perdida_por_mil(), [&] { return perdida(Clave::servidor_perdidos); }),
                    color::apagado) +
        px(24);
    dibujar_icono(dibujo, Icono::candado, ImVec2(x + px(6), medio), px(13), tono(color::texto2));
    x = escribir_en(x + px(18), medio, t(Clave::servidor_cifrado), color::texto2) + px(24);
    escribir_en(x, medio,
                t(sala_.tu_canal() == 0       ? Clave::servidor_voz_sin_canal
                  : !pantalla_.hay_audio      ? Clave::servidor_sin_audio
                  : pantalla_.calidad_alta    ? Clave::servidor_voz_alta
                                              : Clave::servidor_voz_baja),
                color::texto2);
    const std::string_view huella = t(Clave::servidor_huella_verificada);
    const float huella_x = ancho_ - px(12) - medir(huella, Letra::normal, medida::letra).x;
    escribir_en(huella_x, medio, huella, color::texto2);
    dibujar_icono(dibujo, Icono::verificado, ImVec2(huella_x - px(13), medio), px(14), tono(color::verde));
  }

  void diagnostico(ImVec2 abajo_izquierda) const {
    ImGui::SetNextWindowPos(abajo_izquierda, ImGuiCond_Always, ImVec2(0, 1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(16), px(12)));
    if (!ImGui::BeginPopup("##diagnostico")) {
      ImGui::PopStyleVar();
      return;
    }
    const DatosDiagnostico& datos = pantalla_.diagnostico;
    {
      const ConLetra letra(Letra::titulo, medida::letra_bloque);
      ImGui::TextUnformatted(std::string(t(Clave::servidor_diag_titulo)).c_str());
    }
    for (const std::string& linea : {
             sala_.ping() ? con_datos(t(Clave::servidor_diag_ping), {std::to_string(*sala_.ping())})
                          : std::string(t(Clave::servidor_sin_ping)),
             datos.voz_lista ? con_datos(t(Clave::servidor_diag_ping_voz), {std::to_string(datos.ping_voz)})
                             : std::string(t(Clave::servidor_diag_ping_voz_sin)),
             con_datos(t(Clave::servidor_diag_procesador), {std::to_string(static_cast<int>(datos.procesador + 0.5))}),
             con_datos(t(Clave::servidor_diag_ram), {std::to_string(datos.ram_bytes / (1024 * 1024))}),
             perdida(Clave::servidor_diag_perdida),
             con_datos(t(Clave::servidor_diag_colchon), {std::to_string(datos.colchon_ms)}),
             con_datos(t(Clave::servidor_diag_recortes), {std::to_string(datos.recortes)}),
             con_datos(t(Clave::servidor_diag_salida), {std::to_string(datos.salida_ms)})}) {
      ImGui::TextUnformatted(linea.c_str());
    }
    ImGui::EndPopup();
    ImGui::PopStyleVar();
  }

  void dialogo() {
    if (pantalla_.dialogo == Dialogo::ninguno || pantalla_.dialogo == Dialogo::segundo_paso) {
      return;
    }
    if (pantalla_.abrir_dialogo) {
      ImGui::OpenPopup("##dialogo");
      pantalla_.abrir_dialogo = false;
    }
    const Dialogo cual = pantalla_.dialogo;
    const auto* canal = sala_.canal(pantalla_.id_dialogo);
    const bool de_canal = cual == Dialogo::cambiar || cual == Dialogo::borrar;
    const bool con_nombre = cual != Dialogo::borrar && cual != Dialogo::admin;
    const bool con_marca = cual == Dialogo::crear_texto ||
                           (cual == Dialogo::cambiar && canal != nullptr && canal->tipo == TipoCanal::texto);
    const std::string_view ayuda = cual == Dialogo::admin     ? t(Clave::servidor_admin_ayuda)
                                   : cual == Dialogo::liberar ? t(Clave::servidor_liberar_ayuda)
                                   : cual == Dialogo::quitar_segundo_paso ? t(Clave::servidor_quitar_segundo_paso_ayuda)
                                                              : std::string_view();
    const float ancho = px(380);
    const float alto_ayuda = ayuda.empty() ? 0 : alto_envuelto(ayuda, ancho - px(40)) + px(10);
    const float alto = px(64) + (con_nombre ? px(46) : cual == Dialogo::borrar ? px(40) : 0) + alto_ayuda +
                       (con_marca ? px(48) : 0) + (pantalla_.error_dialogo.empty() ? 0 : px(22)) + px(56);
    ImGui::SetNextWindowPos(ImVec2(ancho_ / 2, alto_ / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ancho, alto));
    if (!ImGui::BeginPopupModal("##dialogo", nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoScrollbar)) {
      pantalla_.dialogo = Dialogo::ninguno;
      return;
    }
    if ((de_canal && canal == nullptr) ||
        (cual == Dialogo::admin && sala_.usuarios().count(pantalla_.id_dialogo) == 0)) {
      cerrar_ventana_emergente();
      ImGui::EndPopup();
      pantalla_.dialogo = Dialogo::ninguno;
      return;
    }
    const ImVec2 desde = ImGui::GetWindowPos();
    triangulos(*ImGui::GetWindowDrawList(), desde, ImVec2(desde.x + ancho, desde.y + alto));
    const float x = desde.x + px(20);
    const float interior = ancho - px(40);
    float y = desde.y + px(20);
    const bool es_texto = canal != nullptr && canal->tipo == TipoCanal::texto;
    const std::string nombre_canal = canal == nullptr ? std::string() : canal->nombre;
    const std::string titulo =
        cual == Dialogo::crear_texto ? std::string(t(Clave::servidor_nuevo_texto))
        : cual == Dialogo::crear_voz ? std::string(t(Clave::servidor_nuevo_voz))
        : cual == Dialogo::liberar   ? std::string(t(Clave::servidor_liberar_titulo))
        : cual == Dialogo::quitar_segundo_paso ? std::string(t(Clave::servidor_quitar_segundo_paso_titulo))
        : cual == Dialogo::admin     ? con_datos(t(Clave::servidor_admin_titulo), {pantalla_.nombre_dialogo.data()})
        : cual == Dialogo::cambiar
            ? con_datos(t(es_texto ? Clave::servidor_cambiar_canal_texto : Clave::servidor_cambiar_canal), {nombre_canal})
            : con_datos(t(es_texto ? Clave::servidor_borrar_canal_texto : Clave::servidor_borrar_canal), {nombre_canal});
    escribir_cortado(ImVec2(x, y), interior, titulo, color::texto, Letra::titulo, medida::letra_tarjeta);
    y += px(36);
    bool confirmar = false;
    if (con_nombre) {
      if (ImGui::IsWindowAppearing() || std::exchange(pantalla_.enfocar_dialogo, false)) {
        ImGui::SetKeyboardFocusHere();
      }
      ImGui::SetCursorScreenPos(ImVec2(x, y));
      confirmar = campo("##nombre_canal",
                        t(cual == Dialogo::liberar               ? Clave::servidor_nombre_a_liberar
                          : cual == Dialogo::quitar_segundo_paso ? Clave::servidor_nombre_sin_segundo_paso
                                                                 : Clave::servidor_nombre_del_canal),
                        pantalla_.nombre_dialogo, ImVec2(interior, px(36)), Icono::ninguno,
                        ImGuiInputTextFlags_EnterReturnsTrue, color::pozo);
      y += px(46);
    } else if (cual == Dialogo::borrar) {
      escribir_cortado(ImVec2(x, y), interior,
                       t(canal->tipo == TipoCanal::texto ? Clave::servidor_borrar_texto : Clave::servidor_borrar_voz),
                       color::texto2);
      y += px(40);
    }
    if (!ayuda.empty()) {
      escribir_envuelto(ImVec2(x, y), ayuda, color::texto2, interior);
      y += alto_ayuda;
    }
    if (con_marca) {
      ImGui::SetCursorScreenPos(ImVec2(x, y));
      const int tocada =
          selector_opciones("##marca", {t(Clave::servidor_todos_escriben), t(Clave::servidor_solo_admins_escriben)},
                            pantalla_.marca_dialogo, ImVec2(interior, px(38)), -1, {});
      pantalla_.marca_dialogo = tocada >= 0 ? tocada : pantalla_.marca_dialogo;
      y += px(48);
    }
    if (!pantalla_.error_dialogo.empty()) {
      escribir_cortado(ImVec2(x, y), interior, pantalla_.error_dialogo, color::rojo, Letra::normal, medida::letra_chica);
      y += px(22);
    }
    const std::string_view si = t(cual == Dialogo::borrar    ? Clave::servidor_borrar_si
                                  : cual == Dialogo::cambiar ? Clave::servidor_guardar
                                  : cual == Dialogo::admin   ? Clave::servidor_hacer_admin
                                  : cual == Dialogo::liberar ? Clave::servidor_liberar_si
                                  : cual == Dialogo::quitar_segundo_paso ? Clave::servidor_quitar_segundo_paso_si
                                                             : Clave::servidor_crear);
    const std::string_view no = t(Clave::inicio_cancelar);
    const float ancho_no = ancho_boton(no, Estilo::contorneado);
    const float ancho_si = ancho_boton(si, Estilo::principal);
    ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_no, y + px(6)));
    const bool cancelar = boton("##no", no, Estilo::contorneado, ImVec2(ancho_no, px(medida::alto_principal))) ||
                          ImGui::IsKeyPressed(ImGuiKey_Escape);
    ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_no - px(10) - ancho_si, y + px(6)));
    confirmar = boton("##si", si, Estilo::principal, ImVec2(ancho_si, px(medida::alto_principal))) || confirmar;
    if (cancelar || (confirmar && confirmar_dialogo(canal, con_marca))) {
      cerrar_ventana_emergente();
      pantalla_.dialogo = Dialogo::ninguno;
    }
    ImGui::EndPopup();
  }

  void segundo_paso() {
    const bool hay_otro = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    if (pantalla_.letras_segundo_paso.size() > 0 && pantalla_.dialogo == Dialogo::ninguno && !hay_otro) {
      pantalla_.dialogo = Dialogo::segundo_paso;
      poner(pantalla_.nombre_dialogo, "");
      pantalla_.error_dialogo.clear();
      ImGui::OpenPopup("##segundo_paso");
    }
    if (pantalla_.dialogo != Dialogo::segundo_paso) {
      return;
    }
    const std::string_view ayuda = t(Clave::segundo_paso_ayuda);
    const float ancho = px(440);
    const float interior = ancho - px(40);
    const float modulo = std::max(2.0f, std::floor(px(3)));
    const float lado = static_cast<float>(pantalla_.qr.lado) * modulo;
    const float alto_ayuda = alto_envuelto(ayuda, interior) + px(12);
    const float alto = px(56) + alto_ayuda + lado + px(12) + px(44) + px(46) +
                       (pantalla_.error_dialogo.empty() ? 0 : px(22)) + px(56);
    ImGui::SetNextWindowPos(ImVec2(ancho_ / 2, alto_ / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ancho, alto));
    if (!ImGui::BeginPopupModal("##segundo_paso", nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoScrollbar)) {
      olvidar_segundo_paso(pantalla_);
      pantalla_.dialogo = Dialogo::ninguno;
      return;
    }
    if (pantalla_.letras_segundo_paso.size() == 0) {
      cerrar_ventana_emergente();
      ImGui::EndPopup();
      pantalla_.dialogo = Dialogo::ninguno;
      return;
    }
    const ImVec2 desde = ImGui::GetWindowPos();
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    triangulos(dibujo, desde, ImVec2(desde.x + ancho, desde.y + alto));
    const float x = desde.x + px(20);
    float y = desde.y + px(20);
    escribir_cortado(ImVec2(x, y), interior, t(Clave::segundo_paso_titulo), color::texto, Letra::titulo,
                     medida::letra_tarjeta);
    y += px(36);
    escribir_envuelto(ImVec2(x, y), ayuda, color::texto2, interior);
    y += alto_ayuda;
    dibujar_qr(dibujo, pantalla_.qr, ImVec2(std::floor(x + (interior - lado) / 2), std::floor(y)), modulo);
    y += lado + px(12);
    escribir_cortado(ImVec2(x, y), interior, t(Clave::segundo_paso_a_mano), color::apagado, Letra::normal,
                     medida::letra_chica);
    escribir_cortado(ImVec2(x, y + px(18)), interior, cifrado::texto_de(pantalla_.letras_segundo_paso), color::texto,
                     Letra::fuerte);
    y += px(44);
    if (ImGui::IsWindowAppearing() || std::exchange(pantalla_.enfocar_dialogo, false)) {
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    bool confirmar = campo("##codigo_segundo_paso", t(Clave::segundo_paso_codigo), pantalla_.nombre_dialogo,
                           ImVec2(interior, px(36)), Icono::ninguno,
                           ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsDecimal, color::pozo);
    y += px(46);
    if (!pantalla_.error_dialogo.empty()) {
      escribir_cortado(ImVec2(x, y), interior, pantalla_.error_dialogo, color::rojo, Letra::normal, medida::letra_chica);
      y += px(22);
    }
    const std::string_view si = t(Clave::segundo_paso_activar);
    const std::string_view no = t(Clave::segundo_paso_ahora_no);
    const float ancho_no = ancho_boton(no, Estilo::contorneado);
    const float ancho_si = ancho_boton(si, Estilo::principal);
    ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_no, y + px(6)));
    const bool cancelar = boton("##no", no, Estilo::contorneado, ImVec2(ancho_no, px(medida::alto_principal))) ||
                          (!ImGui::IsWindowAppearing() && ImGui::IsKeyPressed(ImGuiKey_Escape));
    ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_no - px(10) - ancho_si, y + px(6)));
    confirmar = boton("##si", si, Estilo::principal, ImVec2(ancho_si, px(medida::alto_principal))) || confirmar;
    if (confirmar && !cancelar) {
      const auto codigo = cifrado::leer_codigo_totp(pantalla_.nombre_dialogo.data());
      pantalla_.error_dialogo = codigo ? std::string() : std::string(t(Clave::segundo_paso_seis_cifras));
      pantalla_.enfocar_dialogo = true;
      if (codigo) {
        pedido_.ordenes.emplace_back(protocolo::SegundoPaso{*codigo});
        poner(pantalla_.nombre_dialogo, "");
        olvidar_lo_escrito();
      }
    }
    if (cancelar) {
      olvidar_segundo_paso(pantalla_);
      cerrar_ventana_emergente();
      pantalla_.dialogo = Dialogo::ninguno;
    }
    ImGui::EndPopup();
  }

  void avisos_de_seguridad() {
    if (pantalla_.seguridad.empty()) {
      return;
    }
    if (!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
      ImGui::OpenPopup("##seguridad");
    }
    const float ancho = px(440);
    const float interior = ancho - px(40);
    float textos = 0;
    for (const std::string& linea : pantalla_.seguridad) {
      textos += alto_envuelto(linea, interior) + px(10);
    }
    const float lista = std::min(textos, alto_ - px(200));
    const float alto = px(64) + lista + px(56);
    ImGui::SetNextWindowPos(ImVec2(ancho_ / 2, alto_ / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ancho, alto));
    if (!ImGui::BeginPopupModal("##seguridad", nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoScrollbar)) {
      return;
    }
    const ImVec2 desde = ImGui::GetWindowPos();
    triangulos(*ImGui::GetWindowDrawList(), desde, ImVec2(desde.x + ancho, desde.y + alto));
    const float x = desde.x + px(20);
    escribir_cortado(ImVec2(x, desde.y + px(20)), interior, t(Clave::seguridad_avisos_titulo), color::texto, Letra::titulo,
                     medida::letra_tarjeta);
    ImGui::SetCursorScreenPos(ImVec2(x, desde.y + px(56)));
    ImGui::BeginChild("##lineas", ImVec2(interior, lista));
    ImVec2 donde = ImGui::GetCursorScreenPos();
    for (const std::string& linea : pantalla_.seguridad) {
      escribir_envuelto(donde, linea, color::texto2, interior);
      donde.y += alto_envuelto(linea, interior) + px(10);
    }
    ImGui::Dummy(ImVec2(interior, textos));
    ImGui::EndChild();
    const std::string_view entendido = t(Clave::seguridad_entendido);
    const float ancho_si = ancho_boton(entendido, Estilo::principal);
    ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_si, desde.y + alto - px(50)));
    if (boton("##entendido", entendido, Estilo::principal, ImVec2(ancho_si, px(medida::alto_principal))) ||
        (!ImGui::IsWindowAppearing() && (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_Enter)))) {
      pantalla_.seguridad.clear();
      cerrar_ventana_emergente();
    }
    ImGui::EndPopup();
  }

  bool confirmar_dialogo(const protocolo::CanalInfo* canal, bool con_marca) {
    const std::string nombre(pantalla_.nombre_dialogo.data());
    const bool solo_admins = con_marca && pantalla_.marca_dialogo == 1;
    if (pantalla_.dialogo == Dialogo::borrar) {
      pedido_.ordenes.emplace_back(protocolo::BorrarCanal{canal->id});
    } else if (pantalla_.dialogo == Dialogo::admin) {
      pedido_.ordenes.emplace_back(protocolo::NombrarAdmin{pantalla_.id_dialogo, true});
    } else if (!es_nombre_valido(nombre)) {
      pantalla_.error_dialogo = t(Clave::conectar_nombre_invalido);
      pantalla_.enfocar_dialogo = true;
      return false;
    } else if (pantalla_.dialogo == Dialogo::liberar) {
      pedido_.ordenes.emplace_back(protocolo::LiberarNombre{nombre});
    } else if (pantalla_.dialogo == Dialogo::quitar_segundo_paso) {
      pedido_.ordenes.emplace_back(protocolo::QuitarSegundoPaso{nombre});
    } else if (pantalla_.dialogo == Dialogo::cambiar) {
      pedido_.ordenes.emplace_back(protocolo::CambiarCanal{canal->id, nombre, solo_admins});
    } else {
      pedido_.ordenes.emplace_back(
          protocolo::CrearCanal{nombre, con_marca ? TipoCanal::texto : TipoCanal::voz, solo_admins});
    }
    return true;
  }

  void grafico(ImVec2 desde) const {
    const auto& muestras = pantalla_.grafico;
    if (muestras.empty()) {
      return;
    }
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    std::uint32_t maximo = 100;
    for (const Muestra& muestra : muestras) {
      maximo = std::max(maximo, muestra.ping);
    }
    const float paso = px(64) / static_cast<float>(kMuestrasDelGrafico - 1);
    const float alto = px(14);
    std::vector<ImVec2> puntos;
    for (std::size_t i = 0; i < muestras.size(); ++i) {
      const float x = desde.x + px(64) - static_cast<float>(muestras.size() - 1 - i) * paso;
      puntos.emplace_back(x, desde.y + alto - 1 -
                                 (alto - 2) * static_cast<float>(muestras[i].ping) / static_cast<float>(maximo));
      if (muestras[i].perdidos > 0) {
        dibujo.AddLine(ImVec2(x, desde.y), ImVec2(x, desde.y + alto), tono(color::rojo), px(1));
      }
    }
    dibujo.AddPolyline(puntos.data(), static_cast<int>(puntos.size()), tono(color::verde), 0, px(1));
  }

  PantallaServidor& pantalla_;
  cliente::Sala& sala_;
  float ancho_;
  float alto_;
  std::uint64_t ahora_;
  std::string_view mi_nombre_;
  PedidoServidor pedido_;
};

}

std::string lista_de_nombres(Idioma idioma, const std::vector<std::string>& nombres) {
  std::string lista = nombres.empty() ? std::string() : nombres.front();
  for (std::size_t i = 1; i < nombres.size(); ++i) {
    lista = con_datos(texto(idioma, i + 1 == nombres.size() ? Clave::lista_dos : Clave::lista_mas), {lista, nombres[i]});
  }
  return lista;
}

std::string a_quien(Idioma idioma, const cliente::Susurro& susurro) {
  return !susurro.canal.empty()      ? con_datos(texto(idioma, Clave::ajustes_susurro_canal), {susurro.canal})
         : !susurro.personas.empty() ? con_datos(texto(idioma, Clave::ajustes_susurro_personas),
                                                 {lista_de_nombres(idioma, susurro.personas)})
                                     : std::string(texto(idioma, Clave::ajustes_susurro_nadie));
}

std::string nombre_tecla(Idioma idioma, std::uint8_t tecla) {
  const std::uint8_t real = cliente::tecla_para_hablar(tecla);
  constexpr std::array<std::pair<std::uint8_t, Clave>, 9> kConocidas = {{
      {VK_LMENU, Clave::tecla_alt_izquierda},
      {VK_RMENU, Clave::tecla_alt_derecha},
      {VK_LCONTROL, Clave::tecla_ctrl_izquierda},
      {VK_RCONTROL, Clave::tecla_ctrl_derecha},
      {VK_LSHIFT, Clave::tecla_mayus_izquierda},
      {VK_RSHIFT, Clave::tecla_mayus_derecha},
      {VK_MBUTTON, Clave::tecla_mouse_medio},
      {VK_XBUTTON1, Clave::tecla_mouse_4},
      {VK_XBUTTON2, Clave::tecla_mouse_5},
  }};
  for (const auto& [codigo, clave] : kConocidas) {
    if (codigo == real) {
      return std::string(texto(idioma, clave));
    }
  }
  const bool extendida = (real >= VK_PRIOR && real <= VK_HELP) || (real >= VK_LWIN && real <= VK_APPS) ||
                         real == VK_DIVIDE || real == VK_NUMLOCK;
  const UINT escaneo = MapVirtualKeyW(real, 0);
  std::array<wchar_t, 64> nombre{};
  if (escaneo != 0 &&
      GetKeyNameTextW(static_cast<LONG>(escaneo << 16 | (extendida ? 1u << 24 : 0u)), nombre.data(),
                      static_cast<int>(nombre.size())) > 0) {
    return a_utf8(nombre.data());
  }
  return con_datos(texto(idioma, Clave::tecla_otra), {std::to_string(real)});
}

Tarjeta tarjeta_de(Idioma idioma, const protocolo::Adjunto* adjunto, const cliente::VistaDeArchivo* vista) {
  if (adjunto == nullptr && vista == nullptr) {
    return Tarjeta{};
  }
  Tarjeta t;
  const auto con_marca = [idioma](std::string base, std::uint8_t marca) {
    const auto estado = protocolo::marca_para_mostrar(marca);
    if (estado == protocolo::EstadoArchivo::sin_analizar) {
      return con_datos(texto(idioma, Clave::tarjeta_sin_analizar), {base});
    }
    if (estado == protocolo::EstadoArchivo::con_contrasena) {
      return con_datos(texto(idioma, Clave::tarjeta_con_contrasena), {base});
    }
    return base;
  };
  const auto de_estado = [](protocolo::EstadoArchivo estado) {
    switch (estado) {
      case protocolo::EstadoArchivo::bloqueado:
        return std::make_pair(Clave::tarjeta_bloqueado, color::rojo);
      case protocolo::EstadoArchivo::bloqueado_por_windows:
        return std::make_pair(Clave::tarjeta_bloqueado_windows, color::rojo);
      case protocolo::EstadoArchivo::no_se_pudo_analizar:
        return std::make_pair(Clave::tarjeta_no_se_pudo, color::amarillo);
      case protocolo::EstadoArchivo::ya_no_esta:
      case protocolo::EstadoArchivo::por_borrar:
        return std::make_pair(Clave::tarjeta_ya_no_esta, color::apagado);
      default:
        return std::make_pair(Clave::tarjeta_analizando, color::apagado);
    }
  };
  const auto de_falla = [idioma](const cliente::VistaDeArchivo& v) {
    switch (v.falla) {
      case cliente::Falla::rechazada:
        return cliente::explicar(idioma, v.motivo);
      case cliente::Falla::servidor_miente:
        return std::string(texto(idioma, Clave::tarjeta_miente));
      case cliente::Falla::huella_distinta:
        return std::string(texto(idioma, Clave::tarjeta_huella));
      case cliente::Falla::sin_espacio:
        return std::string(texto(idioma, Clave::tarjeta_sin_espacio));
      case cliente::Falla::nombre_invalido:
        return std::string(texto(idioma, Clave::tarjeta_nombre));
      case cliente::Falla::windows_lo_bloqueo:
        return std::string(texto(idioma, Clave::tarjeta_windows));
      case cliente::Falla::cambio_en_la_carpeta:
        return std::string(texto(idioma, Clave::tarjeta_cambio));
      case cliente::Falla::no_esta_en_la_carpeta:
        return std::string(texto(idioma, Clave::tarjeta_no_esta_en_la_carpeta));
      default:
        return std::string(texto(idioma, Clave::tarjeta_disco));
    }
  };
  const auto avance = [&t, idioma](const cliente::VistaDeArchivo& v) {
    t.boton = Boton::cancelar;
    t.avance = v.tamano == 0 ? 0.0f : static_cast<float>(static_cast<double>(v.hecho) / static_cast<double>(v.tamano));
    t.detalle = con_datos(texto(idioma, Clave::tarjeta_avance),
                          {texto_de_tamano(idioma, v.hecho), texto_de_tamano(idioma, v.tamano),
                           std::to_string(static_cast<int>(*t.avance * 100.0f))});
  };
  const auto poner = [&t, idioma](Clave clave, Boton boton) {
    t.detalle = std::string(texto(idioma, clave));
    t.boton = boton;
  };
  if (adjunto != nullptr) {
    const std::string tam = texto_de_tamano(idioma, adjunto->tamano);
    const auto marca = protocolo::marca_para_mostrar(adjunto->marca);
    if (vista != nullptr && vista->subida) {
      t.detalle = con_marca(con_datos(texto(idioma, Clave::tarjeta_enviado), {tam}), adjunto->marca);
      t.boton = vista->ruta.empty() ? Boton::ninguno : Boton::mostrar;
      t.ruta = vista->ruta;
    } else if (vista != nullptr) {
      switch (vista->fase) {
        case cliente::Fase::en_cola:
          poner(Clave::tarjeta_esperando, Boton::cancelar);
          break;
        case cliente::Fase::preparando:
          poner(Clave::tarjeta_preparando, Boton::cancelar);
          break;
        case cliente::Fase::pasando:
          avance(*vista);
          break;
        case cliente::Fase::comprobando:
          poner(Clave::tarjeta_comprobando, Boton::ninguno);
          break;
        case cliente::Fase::lista:
          t.detalle = con_marca(con_datos(texto(idioma, Clave::tarjeta_bajado), {tam}), adjunto->marca);
          t.boton = vista->ruta.empty() ? Boton::ninguno : Boton::mostrar;
          t.ruta = vista->ruta;
          if (vista->sin_marca) {
            t.detalle = con_datos(texto(idioma, Clave::tarjeta_sin_marca), {t.detalle});
            t.color = color::amarillo;
            t.sin_marca = true;
          }
          if (vista->sin_huella) {
            t.detalle = con_datos(texto(idioma, Clave::tarjeta_sin_huella), {t.detalle});
            t.color = color::amarillo;
            t.sin_huella = true;
          }
          break;
        case cliente::Fase::fallo:
          if (vista->falla == cliente::Falla::rechazada && vista->motivo == protocolo::MotivoNegado::ya_no_esta) {
            poner(Clave::tarjeta_ya_no_esta, Boton::ninguno);
          } else {
            t.detalle = de_falla(*vista);
            t.color = vista->falla == cliente::Falla::cambio_en_la_carpeta      ? color::amarillo
                      : vista->falla == cliente::Falla::no_esta_en_la_carpeta ? color::apagado
                                                                              : color::rojo;
            t.boton = Boton::descargar;
          }
          break;
        default:
          poner(Clave::tarjeta_analizando, Boton::ninguno);
          break;
      }
    } else if (!protocolo::esta_publicado(marca)) {
      const auto [clave, color_del_estado] = de_estado(marca);
      poner(clave, Boton::ninguno);
      t.color = color_del_estado;
    } else {
      t.detalle = con_marca(tam, adjunto->marca);
      t.boton = Boton::descargar;
    }
    return t;
  }
  switch (vista->fase) {
    case cliente::Fase::contrasena:
      poner(Clave::tarjeta_contrasena, Boton::cancelar);
      break;
    case cliente::Fase::preparando:
      poner(Clave::tarjeta_preparando, Boton::cancelar);
      if (vista->tamano > 0) {
        t.avance = static_cast<float>(static_cast<double>(vista->hecho) / static_cast<double>(vista->tamano));
      }
      break;
    case cliente::Fase::en_cola:
      poner(Clave::tarjeta_esperando, Boton::cancelar);
      break;
    case cliente::Fase::pasando:
      avance(*vista);
      break;
    case cliente::Fase::lista:
      t.detalle = con_datos(texto(idioma, Clave::tarjeta_enviado), {texto_de_tamano(idioma, vista->tamano)});
      t.boton = Boton::quitar;
      break;
    case cliente::Fase::fallo: {
      const auto marca = protocolo::marca_para_mostrar(vista->estado);
      if (vista->estado != 0 && !protocolo::esta_publicado(marca)) {
        const auto [clave, color_del_estado] = de_estado(marca);
        t.detalle = std::string(texto(idioma, clave));
        t.color = color_del_estado;
      } else {
        t.detalle = de_falla(*vista);
        t.color = color::rojo;
      }
      t.boton = Boton::quitar;
      break;
    }
    default:
      poner(Clave::tarjeta_analizando, Boton::ninguno);
      break;
  }
  return t;
}

std::string cortar_al_medio(std::string_view texto, float ancho, Letra letra, float tamano) {
  if (medir(texto, letra, tamano).x <= ancho) {
    return std::string(texto);
  }
  const std::wstring ancho16 = a_utf16(texto);
  if (ancho16.empty()) {
    return std::string();
  }
  const std::string puntos = "\xE2\x80\xA6";
  const auto armar = [&ancho16, &puntos](std::size_t n) {
    std::size_t cabeza = (n + 1) / 2;
    std::size_t cola = n / 2;
    if (cabeza > 0 && ancho16[cabeza - 1] >= 0xD800 && ancho16[cabeza - 1] <= 0xDBFF) {
      --cabeza;
    }
    if (cola > 0 && ancho16[ancho16.size() - cola] >= 0xDC00 && ancho16[ancho16.size() - cola] <= 0xDFFF) {
      --cola;
    }
    return a_utf8(std::wstring_view(ancho16).substr(0, cabeza)) + puntos +
           a_utf8(std::wstring_view(ancho16).substr(ancho16.size() - cola));
  };
  std::size_t bajo = 0;
  std::size_t alto = ancho16.size();
  while (bajo < alto) {
    const std::size_t medio = (bajo + alto + 1) / 2;
    if (medir(armar(medio), letra, tamano).x <= ancho) {
      bajo = medio;
    } else {
      alto = medio - 1;
    }
  }
  return armar(bajo);
}

PedidoServidor dibujar_servidor(PantallaServidor& pantalla, cliente::Sala& sala) {
  return Dibujo(pantalla, sala).dibujar();
}

void soltar_lejanos(PantallaServidor& pantalla) {
  pantalla.caras.clear();
  pantalla.fechas.clear();
}

void mostrar_segundo_paso(PantallaServidor& pantalla, std::string_view cuenta, gsl::span<const std::uint8_t> secreto) {
  olvidar_segundo_paso(pantalla);
  std::string texto = cifrado::texto_otpauth(cuenta, secreto);
  std::string letras = cifrado::a_base32(secreto);
  if (auto qr = armar_qr(texto)) {
    pantalla.qr = std::move(*qr);
    pantalla.letras_segundo_paso = cifrado::secreto_de(letras);
  }
  mbedtls_platform_zeroize(&texto[0], texto.size());
  mbedtls_platform_zeroize(&letras[0], letras.size());
}

void olvidar_segundo_paso(PantallaServidor& pantalla) {
  auto& tramos = pantalla.qr.tramos;
  mbedtls_platform_zeroize(tramos.data(), tramos.size() * sizeof(TramoQr));
  pantalla.qr = Qr{};
  pantalla.letras_segundo_paso = cifrado::Secreto();
  if (pantalla.dialogo == Dialogo::segundo_paso) {
    mbedtls_platform_zeroize(pantalla.nombre_dialogo.data(), pantalla.nombre_dialogo.size());
    olvidar_lo_escrito();
  }
}

}

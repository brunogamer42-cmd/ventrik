#include "client/ui/inicio.h"

#include <algorithm>
#include <string_view>
#include <vector>

#include <windows.h>
#include <mbedtls/platform_util.h>

#include "client/horas.h"
#include "client/ui/menu_avisos.h"
#include "client/ui/piezas.h"
#include "common/cifrado/huella.h"
#include "common/cifrado/totp.h"
#include "common/red/red.h"
#include "common/texto.h"
#include "common/utf.h"
#include "common/version.h"

namespace ventrik::ui {
namespace {
constexpr float kMargen = 20;
constexpr float kAltoBarra = 68;
constexpr float kAltoPie = 34;
constexpr float kAnchoDerecha = 320;
constexpr float kSeparacion = 24;
constexpr float kAltoTarjeta = 165;
constexpr float kEntreTarjetas = 12;
constexpr float kRelleno = 17;
constexpr float kAltoBoton = 44;

class Dibujo {
 public:
  Dibujo(PantallaInicio& pantalla, const cliente::Guardados& guardados)
      : pantalla_(pantalla), guardados_(guardados), ancho_(ImGui::GetIO().DisplaySize.x),
        alto_(ImGui::GetIO().DisplaySize.y), ahora_(cliente::ahora_ms()) {}

  Pedido dibujar() {
    barra();
    servidores();
    ImGui::SetCursorScreenPos(ImVec2(ancho_ - px(kMargen + kAnchoDerecha), px(93)));
    ImGui::BeginChild("##derecha", ImVec2(px(kMargen + kAnchoDerecha), alto_ - px(kAltoPie + kMargen + 93)));
    const ImVec2 origen = ImGui::GetCursorScreenPos();
    float y = invitacion(origen) + px(16);
    y = futuro(ImVec2(origen.x, y), Clave::inicio_tu_estado, Clave::inicio_tu_estado_ayuda,
               Clave::inicio_disponible, "4", "##estado") + px(16);
    y = identidad(ImVec2(origen.x, y));
    ImGui::SetCursorScreenPos(ImVec2(origen.x, y));
    ImGui::Dummy(ImVec2(1, 1));
    ImGui::EndChild();
    pie();
    oferta();
    avisos();
    segundo_paso();
    otro_enlace();
    if (auto contrasenas = dibujar_dialogo(pantalla_.idioma, pantalla_.dialogo)) {
      pantalla_.contrasenas = std::move(contrasenas);
    }
    return pedido_;
  }

 private:
  std::string_view t(Clave clave) const { return texto(pantalla_.idioma, clave); }

  std::string llega_en(std::string_view etapa) const { return con_datos(t(Clave::inicio_llega_en), {etapa}); }

  void boton_apagado(const char* id, std::string_view etiqueta, Estilo estilo, ImVec2 tamano, Icono icono,
                     std::string_view etapa) const {
    apagado(llega_en(etapa), [&] { boton(id, etiqueta, estilo, tamano, icono); });
  }

  void barra() {
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const float alto = px(kAltoBarra);
    dibujo.AddRectFilled(ImVec2(0, 0), ImVec2(ancho_, alto), tono(color::panel));
    dibujo.AddRectFilled(ImVec2(0, alto), ImVec2(ancho_, alto + 1), tono(color::linea));
    triangulos(dibujo, ImVec2(0, 0), ImVec2(ancho_, alto));
    emblema(ImVec2(px(kMargen), px(13)), px(42), pantalla_.logo);
    const std::string_view programa = t(Clave::titulo_ventana);
    escribir_en(px(73), alto / 2, programa, color::texto, Letra::titulo, medida::letra_servidor);

    float x = ancho_ - px(kMargen);
    const float y = (alto - px(medida::alto_biselado)) / 2;
    if (!guardados_.nombre.empty()) {
      const float ancho_chip = px(68) + medir(guardados_.nombre, Letra::fuerte, medida::letra).x;
      x -= ancho_chip;
      ImGui::SetCursorScreenPos(ImVec2(x, y));
      boton("##yo", "", Estilo::biselado, ImVec2(ancho_chip, px(medida::alto_biselado)));
      avatar(ImVec2(x + px(10), y + 1), px(medida::alto_biselado) - 2, iniciales(guardados_.nombre),
             color::avatar_propio, color::texto, medida::letra_chica);
      escribir_en(x + px(54), y + px(medida::alto_biselado) / 2, guardados_.nombre, color::texto, Letra::fuerte);
      x -= px(8);
    }
    for (const auto& [clave, icono, id] :
         {std::make_tuple(Clave::inicio_ajustes, Icono::ajustes, "##ajustes"),
          std::make_tuple(Clave::inicio_reportar, Icono::reportar, "##reportar")}) {
      const float ancho = ancho_boton(t(clave), Estilo::biselado, icono);
      x -= ancho;
      ImGui::SetCursorScreenPos(ImVec2(x, y));
      const bool apretado = boton(id, t(clave), Estilo::biselado, ImVec2(ancho, px(medida::alto_biselado)), icono);
      if (clave == Clave::inicio_ajustes) {
        pedido_.ajustes = apretado;
      } else {
        pedido_.reportar = apretado;
      }
      x -= px(8);
    }
    const std::string_view rendimiento = t(Clave::inicio_modo_rendimiento);
    const std::string_view visual = t(Clave::inicio_modo_visual);
    ImGui::SetCursorScreenPos(ImVec2(x - ancho_selector_modo(rendimiento, visual), (alto - px(44)) / 2));
    selector_modo(rendimiento, visual, llega_en("10"));
  }

  void servidores() {
    const float izquierda = px(kMargen);
    const float derecha = ancho_ - px(kMargen + kAnchoDerecha + kSeparacion);
    escribir(ImVec2(izquierda, px(92)), t(Clave::inicio_tus_servidores), color::texto, Letra::negrita,
             medida::letra_pagina);
    escribir(ImVec2(izquierda, px(127)), t(Clave::inicio_subtitulo), color::apagado);
    const std::array<std::tuple<Clave, Icono, const char*, const char*>, 3> botones = {
        std::make_tuple(Clave::inicio_explorar, Icono::lupa, "", "##explorar"),
        std::make_tuple(Clave::inicio_buscar_red, Icono::pantalla, "", "##buscar_red"),
        std::make_tuple(Clave::inicio_hostear, Icono::mas, "", "##hostear")};
    float ancho_botones = px(16);
    for (const auto& [clave, icono, etapa, id] : botones) {
      ancho_botones += ancho_boton(t(clave), Estilo::esquineros, icono);
    }
    const float fin_textos =
        izquierda + px(24) +
        std::max(medir(t(Clave::inicio_tus_servidores), Letra::negrita, medida::letra_pagina).x,
                 medir(t(Clave::inicio_subtitulo), Letra::normal, medida::letra).x);
    const bool debajo = derecha - ancho_botones < fin_textos;
    const float bajada = debajo ? px(54) : 0;
    float x = debajo ? izquierda : derecha - ancho_botones;
    for (const auto& [clave, icono, etapa, id] : botones) {
      const float ancho = ancho_boton(t(clave), Estilo::esquineros, icono);
      ImGui::SetCursorScreenPos(ImVec2(x, px(debajo ? 160.0f : 110.0f)));
      const ImVec2 tamano_boton(ancho, px(medida::alto_esquineros));
      if (std::string_view(etapa).empty()) {
        if (boton(id, t(clave), Estilo::esquineros, tamano_boton, icono)) {
          pedido_.accion = clave == Clave::inicio_hostear ? Accion::hostear : Accion::explorar;
        }
      } else {
        boton_apagado(id, t(clave), Estilo::esquineros, tamano_boton, icono, etapa);
      }
      x += ancho + px(8);
    }
    ImGui::SetCursorScreenPos(ImVec2(izquierda, px(164) + bajada));
    campo("##buscar", t(Clave::inicio_buscar), pantalla_.buscar,
          ImVec2(std::min(px(420), derecha - izquierda), px(42)), Icono::lupa, 0, color::panel);

    const std::wstring buscado = nombre_para_comparar(pantalla_.buscar.data());
    std::vector<std::size_t> mios;
    for (std::size_t i = 0; i < pantalla_.mis_servidores.size(); ++i) {
      if (buscado.empty() ||
          nombre_para_comparar(pantalla_.mis_servidores[i].nombre).find(buscado) != std::wstring::npos) {
        mios.push_back(i);
      }
    }
    std::vector<std::size_t> visibles;
    for (std::size_t i = 0; i < guardados_.servidores.size(); ++i) {
      const auto& servidor = guardados_.servidores[i];
      const bool es_mio = std::any_of(pantalla_.mis_servidores.begin(), pantalla_.mis_servidores.end(),
                                      [&servidor](const MiServidor& mio) { return mio.huella == servidor.huella; });
      if (!es_mio && (buscado.empty() || nombre_para_comparar(red::a_texto(servidor.direccion) + " " +
                                                              servidor.nombre + " " + servidor.nombre_canal)
                                                 .find(buscado) != std::wstring::npos)) {
        visibles.push_back(i);
      }
    }

    const float arriba = px(222) + bajada;
    const ImVec2 tamano(derecha - izquierda, std::max(px(kAltoTarjeta), alto_ - px(kAltoPie + kMargen) - arriba));
    ImGui::SetCursorScreenPos(ImVec2(izquierda, arriba));
    ImGui::BeginChild("##tarjetas", tamano);
    const ImVec2 origen = ImGui::GetCursorScreenPos();
    const std::size_t cuantas = mios.size() + visibles.size();
    if (cuantas == 0) {
      escribir_parrafo(t(guardados_.servidores.empty() && pantalla_.mis_servidores.empty() ? Clave::inicio_sin_servidores
                                                                                           : Clave::inicio_sin_resultados),
                       color::apagado, std::min(tamano.x, px(560)));
    }
    const std::size_t columnas = tamano.x >= px(600) ? 2 : 1;
    const std::size_t filas = (cuantas + columnas - 1) / columnas;
    const float alto_total = static_cast<float>(filas) * px(kAltoTarjeta + kEntreTarjetas);
    const float util =
        tamano.x - (alto_total - px(kEntreTarjetas) > tamano.y ? ImGui::GetStyle().ScrollbarSize + px(4) : 0);
    const float ancho = (util - px(kEntreTarjetas) * static_cast<float>(columnas - 1)) / static_cast<float>(columnas);
    for (std::size_t k = 0; k < cuantas; ++k) {
      const ImVec2 lugar(origen.x + static_cast<float>(k % columnas) * (ancho + px(kEntreTarjetas)),
                         origen.y + static_cast<float>(k / columnas) * px(kAltoTarjeta + kEntreTarjetas));
      if (k < mios.size()) {
        ImGui::PushID(static_cast<int>(mios[k]));
        tarjeta_mia(mios[k], lugar, ancho);
      } else {
        ImGui::PushID(red::a_texto(guardados_.servidores[visibles[k - mios.size()]].direccion).c_str());
        tarjeta(visibles[k - mios.size()], lugar, ancho);
      }
      ImGui::PopID();
    }
    if (cuantas > 0) {
      ImGui::SetCursorScreenPos(origen);
      ImGui::Dummy(ImVec2(util, alto_total - px(kEntreTarjetas)));
    }
    ImGui::EndChild();
  }

  void tarjeta(std::size_t cual, ImVec2 desde, float ancho) {
    const cliente::ServidorGuardado& servidor = guardados_.servidores[cual];
    const Intento& intento = pantalla_.intento;
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const ImVec2 hasta(desde.x + ancho, desde.y + px(kAltoTarjeta));
    const bool encima = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(desde, hasta);
    dibujo.AddRectFilled(desde, hasta, tono(color::panel), px(2));
    dibujo.AddRect(desde, hasta, tono(encima ? color::texto : color::linea), px(2));

    const float x = desde.x + px(15);
    const float interior = ancho - px(30);
    avatar(ImVec2(x, desde.y + px(15)), px(48), "", color::elevado, color::texto2, medida::letra);
    dibujar_icono(dibujo, Icono::servidor, ImVec2(x + px(24), desde.y + px(39)), px(20), tono(color::texto2));
    escribir_cortado(ImVec2(x + px(60), desde.y + px(17)), interior - px(60), red::a_texto(servidor.direccion),
                     color::texto, Letra::fuerte, medida::letra_tarjeta);

    const bool es_este =
        intento.fase != Fase::quieta && intento.direccion == servidor.direccion && !intento.desde_formulario;
    ImU32 punto = color::apagado;
    std::string estado = con_datos(t(Clave::inicio_ultima_vez), {cliente::fecha_y_hora_local(servidor.ultima_vez_ms)});
    if (es_este && intento.fase == Fase::conectando) {
      punto = color::amarillo;
      estado = std::string(t(Clave::inicio_conectando));
    }
    dibujo.AddRectFilled(ImVec2(x + px(60), desde.y + px(46)), ImVec2(x + px(66), desde.y + px(52)), tono(punto));
    escribir_cortado(ImVec2(x + px(73), desde.y + px(42)), interior - px(73), estado, color::apagado, Letra::normal,
                     medida::letra_mini);

    ImGui::SetCursorScreenPos(ImVec2(x, desde.y + px(76)));
    if (es_este && intento.fase == Fase::error) {
      ImGui::PushClipRect(ImVec2(x, desde.y + px(76)), ImVec2(x + interior, desde.y + px(104)), true);
      escribir_parrafo(intento.mensaje, color::rojo, interior, medida::letra_mini);
      ImGui::PopClipRect();
      cartel(intento.mensaje);
    } else {
      std::string descripcion = con_datos(t(Clave::inicio_entraste_como), {servidor.nombre});
      if (!servidor.nombre_canal.empty()) {
        descripcion += " " + con_datos(t(Clave::inicio_ultimo_canal), {servidor.nombre_canal});
      }
      escribir_cortado(ImVec2(x, desde.y + px(76)), interior, descripcion, color::texto2);
    }

    const float y = desde.y + px(107);
    const bool ocupado = es_este && intento.fase != Fase::error;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (boton("##entrar",
              t(ocupado ? Clave::inicio_cancelar : Clave::inicio_entrar),
              Estilo::principal,
              ImVec2(interior - px(kAltoBoton + 8), px(kAltoBoton)))) {
      pedido_ = {ocupado ? Accion::desconectar : Accion::entrar_a_guardado, cual};
    }
    ImGui::SetCursorScreenPos(ImVec2(hasta.x - px(15 + kAltoBoton), y));
    if (boton("##mas", "", Estilo::esquineros, ImVec2(px(kAltoBoton), px(kAltoBoton)), Icono::puntos)) {
      ImGui::OpenPopup("##menu");
    }
    if (ImGui::BeginPopup("##menu")) {
      if (ImGui::Selectable(std::string(t(Clave::inicio_entrar_dueno)).c_str())) {
        poner(pantalla_.direccion, red::a_texto(servidor.direccion));
        poner(pantalla_.huella, cifrado::Huella(servidor.huella).a_texto());
        poner(pantalla_.nombre, servidor.nombre);
        pantalla_.codigo.fill('\0');
        pantalla_.enfocar_codigo = true;
      }
      if (ImGui::Selectable(std::string(t(Clave::inicio_quitar)).c_str())) {
        pedido_ = {Accion::quitar, cual};
      }
      ImGui::EndPopup();
    }
    if (encima && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
      ImGui::OpenPopup("##servidor");
    }
    if (ImGui::BeginPopup("##servidor")) {
      const EleccionDeServidor eleccion =
          menu_servidor(pantalla_.idioma, servidor.avisos, false, protocolo::Rol::ninguno, ahora_);
      if (eleccion.avisos) {
        pedido_.avisos = eleccion.avisos;
        pedido_.cual = cual;
        pedido_.guardar = true;
      }
      if (eleccion.abrir_avisos) {
        pantalla_.avisos_de = servidor.direccion;
        pantalla_.abrir_avisos = true;
      }
      ImGui::EndPopup();
    }
  }

  void tarjeta_mia(std::size_t cual, ImVec2 desde, float ancho) {
    const MiServidor& mio = pantalla_.mis_servidores[cual];
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const ImVec2 hasta(desde.x + ancho, desde.y + px(kAltoTarjeta));
    punteado(dibujo, desde, hasta, tono(color::linea2));
    const float x = desde.x + px(15);
    const float interior = ancho - px(30);
    avatar(ImVec2(x, desde.y + px(15)), px(48), "", color::elevado, color::texto2, medida::letra);
    dibujar_icono(dibujo, Icono::servidor, ImVec2(x + px(24), desde.y + px(39)), px(20), tono(color::texto2));
    escribir_cortado(ImVec2(x + px(60), desde.y + px(17)), interior - px(60), mio.nombre, color::texto, Letra::fuerte,
                     medida::letra_tarjeta);
    dibujo.AddRectFilled(ImVec2(x + px(60), desde.y + px(46)), ImVec2(x + px(66), desde.y + px(52)),
                         tono(mio.andando ? color::verde : color::apagado));
    escribir_cortado(ImVec2(x + px(73), desde.y + px(42)), interior - px(73),
                     t(mio.iniciando ? Clave::inicio_mio_iniciando
                       : mio.andando ? Clave::inicio_mio_andando
                                     : Clave::inicio_mio_apagado),
                     color::apagado, Letra::normal, medida::letra_mini);
    const Intento& intento = pantalla_.intento;
    const bool es_este = intento.fase != Fase::quieta && !intento.desde_formulario &&
                         intento.direccion == red::Direccion{0x7F000001, mio.puerto};
    const std::string nota = es_este && intento.fase == Fase::conectando ? std::string(t(Clave::inicio_conectando))
                             : es_este                                    ? intento.mensaje
                             : !mio.nota.empty()                          ? mio.nota
                                 : con_datos(t(Clave::inicio_mio_puerto), {std::to_string(mio.puerto)});
    const bool con_error = (es_este && intento.fase == Fase::error) || (!es_este && mio.nota_es_error);
    ImGui::PushClipRect(ImVec2(x, desde.y + px(70)), ImVec2(x + interior, desde.y + px(104)), true);
    ImGui::SetCursorScreenPos(ImVec2(x, desde.y + px(72)));
    escribir_parrafo(nota, con_error ? color::rojo : color::texto2, interior, medida::letra_mini);
    ImGui::PopClipRect();
    if (con_error) {
      cartel(nota);
    }
    const float y = desde.y + px(107);
    float derecha = hasta.x - px(15);
    ImGui::BeginDisabled(mio.iniciando);
    if (boton_a_la_izquierda("##configurar", t(Clave::inicio_configurar), Estilo::esquineros, derecha, y, kAltoBoton)) {
      pedido_ = {Accion::configurar_mio, cual};
    }
    if (mio.andando &&
        boton_a_la_izquierda("##detener", t(Clave::inicio_detener), Estilo::esquineros, derecha, y, kAltoBoton)) {
      pedido_ = {Accion::detener_mio, cual};
    }
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (boton("##iniciar", t(mio.andando ? Clave::inicio_entrar : Clave::inicio_iniciar_y_entrar),
              mio.andando ? Estilo::principal : Estilo::contorneado, ImVec2(derecha + px(4) - x, px(kAltoBoton)))) {
      pedido_ = {Accion::iniciar_mio, cual};
    }
    ImGui::EndDisabled();
  }

  void avisos() {
    const auto& servidores = guardados_.servidores;
    const auto guardado = std::find_if(servidores.begin(), servidores.end(), [this](const auto& servidor) {
      return pantalla_.avisos_de && servidor.direccion == *pantalla_.avisos_de;
    });
    if (guardado == servidores.end()) {
      return;
    }
    EleccionDeAvisos eleccion = dialogo_avisos(pantalla_.idioma, red::a_texto(guardado->direccion), guardado->avisos,
                                               nullptr, ahora_, pantalla_.abrir_avisos);
    if (eleccion.avisos) {
      pedido_.avisos = std::move(eleccion.avisos);
      pedido_.cual = static_cast<std::size_t>(guardado - servidores.begin());
    }
    pedido_.guardar = pedido_.guardar || eleccion.cerrado;
  }

  void segundo_paso() {
    if (pantalla_.pedir_segundo_paso && !ImGui::IsPopupOpen("##segundo_paso")) {
      ImGui::OpenPopup("##segundo_paso");
    }
    const float ancho = px(380);
    const float interior = ancho - px(40);
    const std::string_view ayuda = t(Clave::segundo_paso_pedir);
    const std::string& error = pantalla_.error_segundo_paso;
    const float alto_ayuda = alto_envuelto(ayuda, interior) + px(10);
    const float alto_error = error.empty() ? 0 : alto_envuelto(error, interior, medida::letra_chica) + px(8);
    const float alto = px(56) + alto_ayuda + px(46) + alto_error + px(56);
    ImGui::SetNextWindowPos(ImVec2(ancho_ / 2, alto_ / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ancho, alto));
    if (!ImGui::BeginPopupModal("##segundo_paso", nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoScrollbar)) {
      return;
    }
    const ImVec2 desde = ImGui::GetWindowPos();
    triangulos(*ImGui::GetWindowDrawList(), desde, ImVec2(desde.x + ancho, desde.y + alto));
    const float x = desde.x + px(20);
    float y = desde.y + px(20);
    escribir_cortado(ImVec2(x, y), interior, t(Clave::segundo_paso_titulo_entrar), color::texto, Letra::titulo,
                     medida::letra_tarjeta);
    y += px(36);
    escribir_envuelto(ImVec2(x, y), ayuda, color::texto2, interior);
    y += alto_ayuda;
    if (ImGui::IsWindowAppearing()) {
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    bool confirmar = campo("##codigo_segundo_paso", t(Clave::segundo_paso_codigo), pantalla_.segundo_paso,
                           ImVec2(interior, px(36)), Icono::ninguno,
                           ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsDecimal, color::pozo);
    if (confirmar && !cifrado::leer_codigo_totp(pantalla_.segundo_paso.data())) {
      ImGui::SetKeyboardFocusHere(-1);
    }
    y += px(46);
    if (!error.empty()) {
      escribir_envuelto(ImVec2(x, y), error, color::rojo, interior, medida::letra_chica);
      y += alto_error;
    }
    const std::string_view si = t(Clave::inicio_entrar);
    const std::string_view no = t(Clave::inicio_cancelar);
    const float ancho_no = ancho_boton(no, Estilo::contorneado);
    const float ancho_si = ancho_boton(si, Estilo::principal);
    ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_no, y + px(6)));
    const bool cancelar = boton("##no", no, Estilo::contorneado, ImVec2(ancho_no, px(medida::alto_principal))) ||
                          (!ImGui::IsWindowAppearing() && ImGui::IsKeyPressed(ImGuiKey_Escape)) ||
                          !pantalla_.pedir_segundo_paso;
    ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_no - px(10) - ancho_si, y + px(6)));
    confirmar = boton("##si", si, Estilo::principal, ImVec2(ancho_si, px(medida::alto_principal))) || confirmar;
    const auto codigo = confirmar && !cancelar ? cifrado::leer_codigo_totp(pantalla_.segundo_paso.data()) : std::nullopt;
    if (confirmar && !cancelar && !codigo) {
      pantalla_.error_segundo_paso = t(Clave::segundo_paso_seis_cifras);
    }
    if (codigo) {
      pedido_.accion = Accion::segundo_paso;
      pedido_.codigo = *codigo;
    }
    if (cancelar || codigo) {
      SecureZeroMemory(pantalla_.segundo_paso.data(), pantalla_.segundo_paso.size());
      olvidar_lo_escrito();
      pantalla_.pedir_segundo_paso = false;
      cerrar_ventana_emergente();
    }
    ImGui::EndPopup();
  }

  template <typename Contenido>
  float con_panel(ImVec2 desde, Clave titulo, bool futuro, Contenido&& contenido) {
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const float ancho = px(kAnchoDerecha);
    dibujo.ChannelsSplit(2);
    dibujo.ChannelsSetCurrent(1);
    ImGui::BeginDisabled(futuro);
    const float x = desde.x + px(kRelleno);
    escribir(ImVec2(x, desde.y + px(17)), t(titulo), color::texto, Letra::titulo, medida::letra_panel);
    ImGui::SetCursorScreenPos(ImVec2(x, desde.y + px(52)));
    contenido(x, ancho - px(2 * kRelleno));
    ImGui::EndDisabled();
    const float abajo = ImGui::GetItemRectMax().y + px(kRelleno);
    dibujo.ChannelsSetCurrent(0);
    panel(desde, ImVec2(desde.x + ancho, abajo));
    dibujo.ChannelsMerge();
    return abajo;
  }

  float invitacion(ImVec2 desde) {
    return con_panel(desde, Clave::inicio_invitacion, false, [this](float x, float interior) {
      if (campo("##enlace", t(Clave::inicio_enlace), pantalla_.enlace, ImVec2(interior, px(medida::alto_campo)))) {
        leer_enlace_escrito(pantalla_);
      }
      const cliente::LecturaDeInvitacion lectura = pantalla_.lectura;
      if (lectura != cliente::LecturaDeInvitacion::vacia) {
        ImGui::SetCursorScreenPos(ImVec2(x, ImGui::GetItemRectMax().y + px(6)));
        std::string texto_lectura;
        if (lectura == cliente::LecturaDeInvitacion::codigo) {
          if (pantalla_.relay_del_codigo.empty()) {
            texto_lectura = t(Clave::inicio_enlace_codigo_sin_relay);
          } else {
            texto_lectura = con_datos(t(Clave::inicio_enlace_codigo), {pantalla_.relay_del_codigo});
          }
        } else {
          texto_lectura = t(lectura == cliente::LecturaDeInvitacion::enlace ? Clave::inicio_enlace_leido
                                                                           : Clave::inicio_enlace_roto);
        }
        escribir_parrafo(texto_lectura,
                         lectura == cliente::LecturaDeInvitacion::enlace   ? color::verde
                         : lectura == cliente::LecturaDeInvitacion::codigo ? color::amarillo
                                                                           : color::rojo,
                         interior, medida::letra_chica);
      }
      ImGui::SetCursorScreenPos(ImVec2(x, ImGui::GetItemRectMax().y + px(10)));
      escribir_parrafo(t(Clave::inicio_invitacion_ayuda), color::apagado, interior, medida::letra_chica);
      float y = ImGui::GetItemRectMax().y + px(12);
      bool enter = false;
      for (const auto& [id, pista, campo_texto] :
           {std::make_tuple("##direccion", Clave::inicio_direccion, &pantalla_.direccion),
            std::make_tuple("##huella", Clave::inicio_huella, &pantalla_.huella),
            std::make_tuple("##nombre", Clave::inicio_nombre, &pantalla_.nombre),
            std::make_tuple("##contrasena", Clave::inicio_contrasena, &pantalla_.contrasena),
            std::make_tuple("##codigo", Clave::inicio_codigo, &pantalla_.codigo)}) {
        const bool es_codigo = campo_texto == &pantalla_.codigo;
        const bool es_contrasena = campo_texto == &pantalla_.contrasena;
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        bool& enfocar = es_codigo ? pantalla_.enfocar_codigo : pantalla_.enfocar_contrasena;
        if ((es_codigo || es_contrasena) && enfocar) {
          ImGui::SetKeyboardFocusHere();
          enfocar = false;
        }
        enter |= campo(id, t(pista), *campo_texto, ImVec2(interior, px(medida::alto_campo)), Icono::ninguno,
                       ImGuiInputTextFlags_EnterReturnsTrue |
                           (es_codigo || es_contrasena ? ImGuiInputTextFlags_Password : 0));
        y += px(medida::alto_campo + 8);
      }
      const Intento& intento = pantalla_.intento;
      const bool conectando = intento.desde_formulario && intento.fase == Fase::conectando;
      ImGui::SetCursorScreenPos(ImVec2(x, y + px(2)));
      if (boton("##entrar_invitacion", t(conectando ? Clave::inicio_cancelar : Clave::inicio_entrar),
                Estilo::principal, ImVec2(interior, px(medida::alto_principal))) ||
          (enter && !conectando)) {
        pedido_ = {conectando ? Accion::desconectar : Accion::entrar_con_formulario, 0};
      }
      const std::string_view aviso = !pantalla_.error_formulario.empty() ? std::string_view(pantalla_.error_formulario)
                                     : conectando ? t(Clave::inicio_conectando)
                                     : intento.desde_formulario && intento.fase == Fase::error
                                         ? std::string_view(intento.mensaje)
                                         : std::string_view();
      if (!aviso.empty()) {
        ImGui::SetCursorScreenPos(ImVec2(x, ImGui::GetItemRectMax().y + px(12)));
        escribir_parrafo(aviso, conectando ? color::apagado : color::rojo, interior, medida::letra_chica);
      }
    });
  }

  float identidad(ImVec2 desde) {
    return con_panel(desde, Clave::inicio_tu_identidad, false, [this](float x, float interior) {
      escribir_parrafo(t(Clave::inicio_tu_identidad_ayuda), color::texto2, interior, medida::letra_chica);
      const Copia copia = pantalla_.copia;
      if (copia != Copia::sin_saber) {
        ImGui::SetCursorScreenPos(ImVec2(x, ImGui::GetItemRectMax().y + px(10)));
        escribir_parrafo(t(copia == Copia::hecha   ? Clave::inicio_con_copia
                           : copia == Copia::falta ? Clave::inicio_sin_copia
                                                   : Clave::inicio_identidad_danada),
                         copia == Copia::hecha ? color::verde : copia == Copia::falta ? color::amarillo : color::rojo,
                         interior, medida::letra_chica);
      }
      ImGui::SetCursorScreenPos(ImVec2(x, ImGui::GetItemRectMax().y + px(14)));
      ImGui::BeginDisabled(copia == Copia::sin_saber);
      pedido_.copia = boton("##identidad", t(copia == Copia::problema ? Clave::inicio_ver_seguridad : Clave::inicio_hacer_copia),
                            Estilo::contorneado, ImVec2(interior, px(medida::alto_principal)));
      ImGui::EndDisabled();
    });
  }

  float futuro(ImVec2 desde, Clave titulo, Clave ayuda, Clave accion, std::string_view etapa, const char* id) {
    return con_panel(desde, titulo, true, [&](float, float interior) {
      escribir_parrafo(t(ayuda), color::texto2, interior, medida::letra_chica);
      ImGui::SetCursorScreenPos(ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + px(14)));
      boton(id, t(accion), Estilo::contorneado, ImVec2(interior, px(medida::alto_principal)));
      cartel(llega_en(etapa));
    });
  }

  void pie() const {
    ImDrawList& dibujo = *ImGui::GetWindowDrawList();
    const float arriba = alto_ - px(kAltoPie);
    dibujo.AddRectFilled(ImVec2(0, arriba), ImVec2(ancho_, alto_), tono(color::panel));
    dibujo.AddRectFilled(ImVec2(0, arriba), ImVec2(ancho_, arriba + 1), tono(color::linea));
    const std::string version = con_datos(t(Clave::inicio_version), {a_texto(kVersionPrograma)});
    const float medio = arriba + px(kAltoPie) / 2;
    const float x = escribir_en(px(kMargen), medio, version, color::apagado, Letra::normal, medida::letra_chica);
    escribir_en(x + px(20), medio, t(Clave::inicio_pie_modo), color::apagado, Letra::normal, medida::letra_chica);
    if (!pantalla_.aviso.empty() && !pantalla_.ofrecer_reporte) {
      escribir_en(ancho_ - px(kMargen) - medir(pantalla_.aviso, Letra::normal, medida::letra_chica).x, medio,
                  pantalla_.aviso, color::amarillo, Letra::normal, medida::letra_chica);
    }
  }

  void oferta() {
    if (!pantalla_.ofrecer_reporte) {
      return;
    }
    const float alto_boton = px(26);
    const float medio = alto_ - px(kAltoPie) / 2;
    const float y = medio - alto_boton / 2;
    const std::string_view reportarlo = t(Clave::inicio_reporte_reportarlo);
    const std::string_view ahora_no = t(Clave::inicio_reporte_ahora_no);
    const float ancho_si = ancho_boton(reportarlo, Estilo::biselado);
    const float ancho_no = ancho_boton(ahora_no, Estilo::contorneado);
    float x = ancho_ - px(kMargen) - ancho_si;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    pedido_.reportar_cierre = boton("##reportarlo", reportarlo, Estilo::biselado, ImVec2(ancho_si, alto_boton));
    x -= px(8) + ancho_no;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    pedido_.olvidar_cierre = boton("##ahora_no", ahora_no, Estilo::contorneado, ImVec2(ancho_no, alto_boton));
    const std::string_view cartel = t(Clave::inicio_reporte_cierre);
    escribir_en(x - px(12) - medir(cartel, Letra::normal, medida::letra_chica).x, medio, cartel, color::amarillo,
                Letra::normal, medida::letra_chica);
  }

  void otro_enlace() {
    if (!pantalla_.otro_enlace.empty() && !ImGui::IsPopupOpen("##otro_enlace")) {
      ImGui::OpenPopup("##otro_enlace");
    }
    const float ancho = px(380);
    const float interior = ancho - px(40);
    const std::string_view ayuda = t(Clave::inicio_otro_enlace_ayuda);
    const float alto_ayuda = alto_envuelto(ayuda, interior) + px(10);
    const float alto = px(56) + alto_ayuda + px(56);
    ImGui::SetNextWindowPos(ImVec2(ancho_ / 2, alto_ / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ancho, alto));
    if (!ImGui::BeginPopupModal("##otro_enlace", nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoScrollbar)) {
      return;
    }
    const ImVec2 desde = ImGui::GetWindowPos();
    triangulos(*ImGui::GetWindowDrawList(), desde, ImVec2(desde.x + ancho, desde.y + alto));
    const float x = desde.x + px(20);
    float y = desde.y + px(20);
    escribir_cortado(ImVec2(x, y), interior, t(Clave::inicio_otro_enlace), color::texto, Letra::titulo,
                     medida::letra_tarjeta);
    y += px(36);
    escribir_envuelto(ImVec2(x, y), ayuda, color::texto2, interior);
    y += alto_ayuda;
    const std::string_view si = t(Clave::inicio_ver_el_nuevo);
    const std::string_view no = t(Clave::inicio_seguir_con_este);
    const float ancho_no = ancho_boton(no, Estilo::contorneado);
    const float ancho_si = ancho_boton(si, Estilo::principal);
    ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_no, y + px(6)));
    const bool seguir = boton("##seguir", no, Estilo::contorneado, ImVec2(ancho_no, px(medida::alto_principal))) ||
                        (!ImGui::IsWindowAppearing() && ImGui::IsKeyPressed(ImGuiKey_Escape)) ||
                        pantalla_.otro_enlace.empty();
    ImGui::SetCursorScreenPos(ImVec2(x + interior - ancho_no - px(10) - ancho_si, y + px(6)));
    const bool ver = boton("##ver_nuevo", si, Estilo::principal, ImVec2(ancho_si, px(medida::alto_principal)));
    if (ver || seguir) {
      elegir_otro_enlace(pantalla_, ver && !seguir);
      cerrar_ventana_emergente();
    }
    ImGui::EndPopup();
  }

  PantallaInicio& pantalla_;
  const cliente::Guardados& guardados_;
  const float ancho_;
  const float alto_;
  std::uint64_t ahora_;
  Pedido pedido_;
};

}

Pedido dibujar_inicio(PantallaInicio& pantalla, const cliente::Guardados& guardados) {
  return Dibujo(pantalla, guardados).dibujar();
}

void leer_enlace_escrito(PantallaInicio& pantalla) {
  const auto leida = cliente::leer_invitacion(pantalla.enlace.data(), cliente::reglas_de_esta_pc());
  pantalla.lectura = leida.lectura;
  if (leida.lectura == cliente::LecturaDeInvitacion::enlace) {
    poner(pantalla.direccion, leida.direcciones.empty() ? std::string() : red::a_texto(leida.direcciones.front()));
    poner(pantalla.huella, cifrado::Huella(*leida.huella).a_texto());
  }
}

void llegar_enlace(PantallaInicio& pantalla, std::string enlace) {
  if (enlace.size() >= pantalla.enlace.size()) {
    mbedtls_platform_zeroize(enlace.data(), enlace.size());
    return;
  }
  if (pantalla.enlace[0] == '\0') {
    mbedtls_platform_zeroize(pantalla.enlace.data(), pantalla.enlace.size());
    std::copy(enlace.begin(), enlace.end(), pantalla.enlace.begin());
    leer_enlace_escrito(pantalla);
  } else if (enlace != std::string_view(pantalla.enlace.data())) {
    mbedtls_platform_zeroize(pantalla.otro_enlace.data(), pantalla.otro_enlace.size());
    pantalla.otro_enlace = enlace;
  }
  mbedtls_platform_zeroize(enlace.data(), enlace.size());
}

void elegir_otro_enlace(PantallaInicio& pantalla, bool ver_el_nuevo) {
  if (ver_el_nuevo && !pantalla.otro_enlace.empty()) {
    mbedtls_platform_zeroize(pantalla.enlace.data(), pantalla.enlace.size());
    std::copy(pantalla.otro_enlace.begin(), pantalla.otro_enlace.end(), pantalla.enlace.begin());
    leer_enlace_escrito(pantalla);
  }
  mbedtls_platform_zeroize(pantalla.otro_enlace.data(), pantalla.otro_enlace.size());
  pantalla.otro_enlace.clear();
}

}

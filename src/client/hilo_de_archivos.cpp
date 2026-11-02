#include "client/hilo_de_archivos.h"

#include <algorithm>
#include <array>
#include <utility>

struct IUnknown;

#include <winsock2.h>
#include <windows.h>
#include <objbase.h>

#include "client/descargas.h"
#include "client/horas.h"
#include "common/archivos.h"
#include "common/cifrado/inicio.h"
#include "common/tipos_de_archivo.h"
#include "common/utf.h"

namespace ventrik::cliente {
namespace {
void poner_cubo(velocidad::Cubo& cubo, std::uint32_t por_segundo) {
  cubo.por_segundo = por_segundo;
  cubo.rafaga = std::max<std::uint64_t>(por_segundo / 2, 2 * protocolo::kBytesPedazo);
  cubo.disponibles = static_cast<double>(cubo.rafaga);
  cubo.ultimo = 0;
}

std::chrono::milliseconds al_azar(std::chrono::milliseconds desde, std::chrono::milliseconds hasta) {
  if (hasta <= desde) {
    return desde;
  }
  std::array<std::uint8_t, 4> azar{};
  if (cifrado::aleatorio(nullptr, azar.data(), azar.size()) != 0) {
    return desde;
  }
  const std::uint32_t valor = static_cast<std::uint32_t>(azar[0]) | (static_cast<std::uint32_t>(azar[1]) << 8) |
                              (static_cast<std::uint32_t>(azar[2]) << 16) | (static_cast<std::uint32_t>(azar[3]) << 24);
  const auto rango = static_cast<std::uint64_t>((hasta - desde).count()) + 1;
  return desde + std::chrono::milliseconds(static_cast<std::chrono::milliseconds::rep>(valor % rango));
}
}

HiloDeArchivos::HiloDeArchivos(OpcionesHilo opciones)
    : opciones_(std::move(opciones)), motor_(opciones_.motor), motor_pedido_(opciones_.motor) {
  poner_cubo(cubo_bajada_, opciones_.bajada_por_segundo);
  poner_cubo(cubo_subida_, opciones_.subida_por_segundo);
}

HiloDeArchivos::~HiloDeArchivos() { parar(); }

void HiloDeArchivos::ordenar(OrdenDeArchivos orden) {
  bool arrancar = false;
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    if (terminar_) {
      return;
    }
    ordenes_.push_back(std::move(orden));
    arrancar = !std::exchange(corriendo_, true);
  }
  despertador_.despertar();
  if (arrancar) {
    if (hilo_.joinable()) {
      hilo_.join();
    }
    hilo_ = std::thread([this] { correr(); });
  }
}

void HiloDeArchivos::subir(std::wstring ruta, std::uint32_t canal) { ordenar(OrdenSubir{std::move(ruta), canal}); }

void HiloDeArchivos::bajar(const protocolo::Adjunto& adjunto, std::uint32_t canal) {
  ordenar(OrdenBajar{adjunto, canal});
}

void HiloDeArchivos::retomar(const std::vector<TransferenciaGuardada>& a_medias) {
  for (const TransferenciaGuardada& una : a_medias) {
    ordenar(una);
  }
}

void HiloDeArchivos::cancelar(std::uint32_t id) {
  cortar_ = id;
  ordenar(OrdenCancelar{id});
}

void HiloDeArchivos::contrasena(std::uint32_t id, cifrado::Secreto secreto) {
  cancelar_revision_ = false;
  ordenar(OrdenContrasena{id, std::move(secreto)});
}

void HiloDeArchivos::dejar_de_revisar() { cancelar_revision_ = true; }

void HiloDeArchivos::pase(const protocolo::Pase32& pase) {
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    pase_ = pase;
  }
  despertador_.despertar();
}

void HiloDeArchivos::politica(const protocolo::PoliticaDeArchivos& politica) {
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    politica_ = politica;
    motor_pedido_.tamano_maximo = politica.tamano_maximo == 0
                                      ? protocolo::kMaximoTamanoArchivo
                                      : std::min(politica.tamano_maximo, protocolo::kMaximoTamanoArchivo);
    motor_nuevo_ = motor_pedido_;
  }
  despertador_.despertar();
}

void HiloDeArchivos::estado_de_archivo(const protocolo::EstadoDeArchivo& estado) { ordenar(estado); }

void HiloDeArchivos::ajustes(std::wstring carpeta, std::uint32_t bajada_por_segundo, std::uint32_t subida_por_segundo) {
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    motor_pedido_.carpeta = std::move(carpeta);
    motor_nuevo_ = motor_pedido_;
    velocidades_ = std::make_pair(bajada_por_segundo, subida_por_segundo);
  }
  despertador_.despertar();
}

NovedadesDeArchivos HiloDeArchivos::tomar() {
  const std::lock_guard<std::mutex> guardia(candado_);
  return std::exchange(novedades_, NovedadesDeArchivos{});
}

std::vector<TransferenciaGuardada> HiloDeArchivos::parar() {
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    terminar_ = true;
  }
  seguir_ = false;
  cancelar_revision_ = true;
  despertador_.despertar();
  cancelar_.despertar();
  if (hilo_.joinable()) {
    hilo_.join();
  }
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    corriendo_ = false;
  }
  return motor_.a_medias(opciones_.destino);
}

bool HiloDeArchivos::corriendo() const {
  const std::lock_guard<std::mutex> guardia(candado_);
  return corriendo_;
}

void HiloDeArchivos::avisar() {
  if (opciones_.al_haber_novedades) {
    opciones_.al_haber_novedades();
  }
}

void HiloDeArchivos::correr() {
  const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  for (;;) {
    if (!aplicar_ordenes()) {
      const std::lock_guard<std::mutex> guardia(candado_);
      corriendo_ = false;
      break;
    }
    publicar(false);
    if (const auto id = motor_.por_preparar()) {
      motor_.preparar(*id, [this, cual = *id] { return seguir_.load() && cortar_.load() != cual; });
      continue;
    }
    bool salir = false;
    {
      const std::lock_guard<std::mutex> guardia(candado_);
      if (ordenes_.empty() && !motor_.hay_trabajo()) {
        corriendo_ = false;
        salir = true;
      }
    }
    if (salir) {
      break;
    }
    paso_de_red();
  }
  cerrar_conexion(false);
  publicar(true);
  if (SUCCEEDED(com)) {
    CoUninitialize();
  }
}

bool HiloDeArchivos::aplicar_ordenes() {
  std::deque<OrdenDeArchivos> ordenes;
  std::optional<OpcionesMotor> nuevo;
  std::optional<std::pair<std::uint32_t, std::uint32_t>> velocidades;
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    if (terminar_) {
      return false;
    }
    ordenes.swap(ordenes_);
    nuevo.swap(motor_nuevo_);
    velocidades.swap(velocidades_);
  }
  if (nuevo) {
    motor_.cambiar(*nuevo);
  }
  if (velocidades) {
    poner_cubo(cubo_bajada_, velocidades->first);
    poner_cubo(cubo_subida_, velocidades->second);
  }
  for (OrdenDeArchivos& orden : ordenes) {
    aplicar(orden);
  }
  return true;
}

void HiloDeArchivos::aplicar(OrdenDeArchivos& orden) {
  if (const auto* subir = std::get_if<OrdenSubir>(&orden)) {
    const std::string nombre = nombre_de_ruta(subir->ruta);
    const bool pide = hay_que_pedir_contrasena(subir->ruta);
    const std::uint32_t id = motor_.subir({subir->ruta, subir->canal, nombre, pide, std::nullopt, std::nullopt});
    if (pide && id != 0) {
      std::uint64_t tamano = 0;
      WIN32_FILE_ATTRIBUTE_DATA datos{};
      if (GetFileAttributesExW(subir->ruta.c_str(), GetFileExInfoStandard, &datos)) {
        tamano = (static_cast<std::uint64_t>(datos.nFileSizeHigh) << 32) | datos.nFileSizeLow;
      }
      bool falta_base = false;
      for (const auto cual :
           {protocolo::BaseDeVirus::principal, protocolo::BaseDeVirus::diaria, protocolo::BaseDeVirus::bytecode}) {
        falta_base = falta_base || !antivirus::leer_cabecera_de_archivo(opciones_.antivirus.carpeta_base + L"\\" +
                                                                        antivirus::nombre_de_base(cual));
      }
      {
        const std::lock_guard<std::mutex> guardia(candado_);
        novedades_.pide_contrasena =
            PideContrasena{id, nombre, tamano, subir->canal, politica_ && politica_->rechaza_comprimidos, falta_base};
      }
      avisar();
    }
  } else if (const auto* bajar = std::get_if<OrdenBajar>(&orden)) {
    motor_.bajar({bajar->adjunto, bajar->canal, std::wstring()});
  } else if (const auto* cancelar = std::get_if<OrdenCancelar>(&orden)) {
    motor_.cancelar(cancelar->id);
  } else if (auto* contrasena = std::get_if<OrdenContrasena>(&orden)) {
    revisar(contrasena->id, std::move(contrasena->secreto));
  } else if (const auto* guardada = std::get_if<TransferenciaGuardada>(&orden)) {
    if (guardada->subida) {
      const bool con_numero = guardada->numero != protocolo::NumeroDeSubida{};
      motor_.subir({a_utf16(guardada->ruta), guardada->canal, guardada->nombre, false,
                    con_numero ? std::optional<protocolo::NumeroDeSubida>(guardada->numero) : std::nullopt,
                    guardada->huella});
    } else {
      protocolo::Adjunto adjunto;
      adjunto.id = guardada->archivo;
      adjunto.nombre = guardada->nombre;
      adjunto.tamano = guardada->tamano;
      adjunto.huella = guardada->huella;
      adjunto.marca = static_cast<std::uint8_t>(protocolo::EstadoArchivo::analizado);
      motor_.bajar({adjunto, guardada->canal, a_utf16(guardada->ruta)});
    }
    if (!conexion_) {
      reintentar_desde_ = std::max(reintentar_desde_, std::chrono::steady_clock::now() +
                                                          al_azar(opciones_.espera_minima, opciones_.espera_maxima));
    }
  } else if (const auto* estado = std::get_if<protocolo::EstadoDeArchivo>(&orden)) {
    motor_.estado_del_servidor(*estado);
  }
}

void HiloDeArchivos::publicar(bool forzar) {
  const auto ahora = std::chrono::steady_clock::now();
  const bool cambio = motor_.cambios() != cambios_publicados_;
  const bool avance = motor_.progreso() != progreso_publicado_ && ahora - publicado_ >= kPublicarProgresoCada;
  const std::uint32_t listas = motor_.bajadas_listas();
  if (!forzar && !cambio && !avance && listas == listas_publicadas_) {
    return;
  }
  auto vistas = motor_.vistas();
  std::optional<std::vector<TransferenciaGuardada>> a_medias;
  if (cambio || forzar) {
    a_medias = motor_.a_medias(opciones_.destino);
  }
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    novedades_.vistas = std::move(vistas);
    if (a_medias) {
      novedades_.a_medias = std::move(a_medias);
    }
    novedades_.bajadas_listas += listas - listas_publicadas_;
  }
  cambios_publicados_ = motor_.cambios();
  progreso_publicado_ = motor_.progreso();
  listas_publicadas_ = listas;
  publicado_ = ahora;
  avisar();
}

bool HiloDeArchivos::hay_que_pedir_contrasena(const std::wstring& ruta) {
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    if (!politica_ || !politica_->antivirus) {
      return false;
    }
  }
  const HANDLE h = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return false;
  }
  antivirus::Manija archivo(h);
  const auto largo = largo_de(archivo.get());
  if (!largo) {
    return false;
  }
  std::vector<std::uint8_t> cabecera(static_cast<std::size_t>(std::min<std::uint64_t>(*largo, kBytesCabeceraArchivo)));
  if (!leer_tramo(archivo.get(), 0, cabecera)) {
    return false;
  }
  const auto reconocido = tipos::reconocer(cabecera);
  if (!tipos::es_comprimido(reconocido.real)) {
    return false;
  }
  const tipos::Contrasena por_cabecera = tipos::contrasena_por_cabecera(reconocido.real, cabecera);
  archivo.reset();
  return por_cabecera == tipos::Contrasena::si ||
         (por_cabecera == tipos::Contrasena::no_se_sabe && siete_zip_pide_contrasena(ruta, opciones_.comprimidos));
}

void HiloDeArchivos::revisar(std::uint32_t id, cifrado::Secreto secreto) {
  const Transferencia* t = motor_.buscar(id);
  if (t == nullptr || t->paso != Paso::contrasena) {
    return;
  }
  const std::wstring ruta = t->ruta;
  const auto analizador = antivirus::clamav(
      opciones_.antivirus,
      antivirus::entorno_de_la_pc(opciones_.en_la_voz ? opciones_.en_la_voz : std::function<bool()>([] { return false; })));
  if (!analizador) {
    {
      const std::lock_guard<std::mutex> guardia(candado_);
      novedades_.fin_protegido = Motivo::sin_antivirus;
    }
    avisar();
    return;
  }
  OpcionesDeComprimido opciones = opciones_.comprimidos;
  opciones.conseguir_base = [this] { return conseguir_base(); };
  Revisado revisado = revisar_comprimido(
      ruta, secreto, *analizador, opciones,
      [this](Etapa etapa) {
        {
          const std::lock_guard<std::mutex> guardia(candado_);
          novedades_.etapas.push_back(etapa);
        }
        avisar();
      },
      &cancelar_revision_);
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    novedades_.fin_protegido = revisado.motivo;
  }
  avisar();
  if (revisado.motivo == Motivo::listo) {
    motor_.con_contrasena(id, std::move(revisado.trabado), revisado.tamano);
  } else if (revisado.motivo == Motivo::cancelado) {
    motor_.cancelar(id);
  }
}

bool HiloDeArchivos::conseguir_base() {
#if !defined(VENTRIK_CLASICA)
  if (opciones_.freshclam) {
    const auto actualizada = antivirus::actualizar_base(opciones_.antivirus);
    if (actualizada == antivirus::Actualizacion::al_dia || actualizada == antivirus::Actualizacion::actualizada) {
      return true;
    }
  }
#endif
  return bajar_base_del_servidor();
}

bool HiloDeArchivos::bajar_base_del_servidor() {
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    if (!politica_ || !politica_->comparte_base) {
      return false;
    }
  }
  const std::wstring& carpeta = opciones_.antivirus.carpeta_base;
  std::array<std::uint32_t, 3> ids{};
  for (std::size_t i = 0; i < ids.size(); ++i) {
    const auto cual = static_cast<protocolo::BaseDeVirus>(i);
    const auto cabecera = antivirus::verificar_cvd_de_archivo(carpeta + L"\\" + antivirus::nombre_de_base(cual), cual);
    ids[i] = motor_.bajar_base(cual, cabecera ? cabecera->version : 0);
    if (ids[i] == 0) {
      for (std::size_t j = 0; j < i; ++j) {
        motor_.cancelar(ids[j]);
      }
      return false;
    }
  }
  const auto hasta = std::chrono::steady_clock::now() + kTiempoParaLaBase;
  const auto falta = [this, &ids] {
    return std::any_of(ids.begin(), ids.end(), [this](std::uint32_t id) {
      const Transferencia* t = motor_.buscar(id);
      return t != nullptr && t->paso != Paso::hecho;
    });
  };
  while (falta()) {
    if (!seguir_ || cancelar_revision_ || std::chrono::steady_clock::now() >= hasta) {
      for (const std::uint32_t id : ids) {
        motor_.cancelar(id);
      }
      return false;
    }
    paso_de_red();
  }
  crear_carpetas(carpeta);
  bool bien = true;
  for (std::size_t i = 0; i < ids.size(); ++i) {
    const Transferencia* t = motor_.buscar(ids[i]);
    if (t != nullptr && t->fase == Fase::lista) {
      const auto datos = motor_.tomar_datos(ids[i]);
      bien = antivirus::instalar_base(carpeta, static_cast<protocolo::BaseDeVirus>(i), datos, ahora_ms()) && bien;
      continue;
    }
    const bool ya_tiene = t != nullptr && t->falla == Falla::rechazada &&
                          t->motivo == protocolo::MotivoNegado::ya_no_esta;
    bien = ya_tiene && bien;
    motor_.cancelar(ids[i]);
  }
  return bien;
}

void HiloDeArchivos::paso_de_red() {
  const auto ahora = std::chrono::steady_clock::now();
  if (!motor_.necesita_conexion()) {
    cerrar_conexion(false);
    esperar(std::chrono::seconds(60), false, false);
    return;
  }
  if (!conexion_) {
    if (ahora < reintentar_desde_) {
      esperar(std::min<std::chrono::milliseconds>(
                  std::chrono::seconds(1),
                  std::chrono::duration_cast<std::chrono::milliseconds>(reintentar_desde_ - ahora) +
                      std::chrono::milliseconds(1)),
              false, false);
      return;
    }
    std::optional<protocolo::Pase32> pase;
    {
      const std::lock_guard<std::mutex> guardia(candado_);
      pase.swap(pase_);
    }
    if (!pase) {
      if (!pase_pendiente_ || ahora - pase_pedido_ >= kEsperaDelPase) {
        pase_pendiente_ = true;
        pase_pedido_ = ahora;
        {
          const std::lock_guard<std::mutex> guardia(candado_);
          novedades_.pedir_pase = true;
        }
        avisar();
      }
      esperar(std::chrono::seconds(1), false, false);
      return;
    }
    pase_pendiente_ = false;
    const bool conectado = conectar(*pase);
    cifrado::borrar(*pase);
    if (!conectado) {
      cerrar_conexion(true);
    }
    return;
  }
  const auto us = std::chrono::duration_cast<std::chrono::microseconds>(ahora.time_since_epoch()).count();
  velocidad::recargar(cubo_bajada_, us);
  velocidad::recargar(cubo_subida_, us);
  motor_.producir(salida_, cubo_bajada_, cubo_subida_);
  bool quiere_escribir = false;
  bool llego = false;
  if (!escribir_salida(quiere_escribir) || !leer_entrada(llego)) {
    cerrar_conexion(true);
    return;
  }
  std::chrono::milliseconds tiempo(1000);
  const auto tope = motor_.espera(cubo_bajada_, cubo_subida_);
  if (tope > 0) {
    tiempo = std::min(tiempo, std::chrono::milliseconds(tope / 1000 + 1));
  }
  if (llego || conexion_->tls().hay_datos_guardados()) {
    tiempo = std::chrono::milliseconds(0);
  }
  esperar(tiempo, true, quiere_escribir);
}

bool HiloDeArchivos::conectar(const protocolo::Pase32& pase) {
  OpcionesConexion opciones;
  opciones.tiempo_para_conectar = opciones_.tiempo_para_conectar;
  opciones.tiempo_para_saludar = opciones_.tiempo_para_saludar;
  opciones.cancelar = &cancelar_.socket();
  std::uint8_t en_vuelo = 0;
  conexion_ = abrir_conexion_de_archivos(opciones_.destino, opciones_.huella, pase, opciones, en_vuelo);
  if (!conexion_) {
    return false;
  }
  salida_.clear();
  motor_.conectada(en_vuelo);
  return true;
}

void HiloDeArchivos::cerrar_conexion(bool reintentar_mas_tarde) {
  if (conexion_) {
    conexion_.reset();
    salida_.clear();
    motor_.desconectada();
  }
  if (reintentar_mas_tarde) {
    reintentar_desde_ = std::chrono::steady_clock::now() + al_azar(opciones_.espera_minima, opciones_.espera_maxima);
  }
}

bool HiloDeArchivos::escribir_salida(bool& quiere_escribir) {
  std::size_t enviado = 0;
  while (enviado < salida_.size()) {
    std::size_t escritos = 0;
    const auto paso = conexion_->tls().escribir(gsl::span<const std::uint8_t>(salida_).subspan(enviado), escritos);
    if (paso == cifrado::Paso::listo) {
      enviado += escritos;
      continue;
    }
    if (paso == cifrado::Paso::esperar_escritura) {
      quiere_escribir = true;
      break;
    }
    if (paso != cifrado::Paso::esperar_lectura) {
      return false;
    }
    break;
  }
  salida_.erase(salida_.begin(), salida_.begin() + static_cast<std::ptrdiff_t>(enviado));
  return true;
}

bool HiloDeArchivos::leer_entrada(bool& llego) {
  for (int lectura = 0; lectura < 16; ++lectura) {
    std::array<std::uint8_t, 16384> recibido{};
    std::size_t leidos = 0;
    const auto paso = conexion_->tls().leer(recibido, leidos);
    if (paso == cifrado::Paso::listo) {
      gsl::span<const std::uint8_t> datos = gsl::span<const std::uint8_t>(recibido).first(leidos);
      while (auto marco = conexion_->ensamblador().siguiente(datos)) {
        llego = true;
        if (!motor_.recibir(*marco)) {
          return false;
        }
      }
      if (conexion_->ensamblador().error()) {
        return false;
      }
      continue;
    }
    if (paso == cifrado::Paso::cerrado || paso == cifrado::Paso::error) {
      return false;
    }
    break;
  }
  return true;
}

void HiloDeArchivos::esperar(std::chrono::milliseconds tiempo, bool con_conexion, bool para_escribir) {
  fd_set lectura;
  fd_set escritura;
  FD_ZERO(&lectura);
  FD_ZERO(&escritura);
  FD_SET(static_cast<SOCKET>(despertador_.socket().get()), &lectura);
  if (con_conexion && conexion_) {
    const auto canal = static_cast<SOCKET>(conexion_->canal().get());
    FD_SET(canal, &lectura);
    if (para_escribir) {
      FD_SET(canal, &escritura);
    }
  }
  timeval espera{};
  espera.tv_sec = static_cast<long>(tiempo.count() / 1000);
  espera.tv_usec = static_cast<long>((tiempo.count() % 1000) * 1000);
  const int listos = select(0, &lectura, &escritura, nullptr, &espera);
  despertares_.fetch_add(1, std::memory_order_relaxed);
  if (listos < 0) {
    Sleep(10);
  }
  if (listos > 0) {
    despertador_.vaciar();
  }
}

}

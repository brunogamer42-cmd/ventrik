#include "server/archivos.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <limits>
#include <memory>
#include <utility>

#include <winsock2.h>
#include <windows.h>

namespace ventrik::servidor {
namespace {
using Reloj = std::chrono::steady_clock;

constexpr int kLecturasPorVuelta = 16;
constexpr std::chrono::milliseconds kEsperaMaxima{1000};

std::uint64_t milisegundos_de_ahora() {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::system_clock::now().time_since_epoch())
                                        .count());
}

std::optional<antivirus::Conclusion> copiar_para_analizar(const PedidoDeAnalisis& pedido) {
  const auto conclusion_de = [](const std::wstring& ruta, unsigned long error) {
    return disco::lo_comio_windows(ruta, error) ? antivirus::Conclusion::bloqueado_por_windows
                                                : antivirus::Conclusion::no_se_pudo;
  };
  unsigned long error = 0;
  disco::Archivo origen = disco::Archivo::abrir_para_leer(pedido.ruta, error);
  if (!origen.valido()) {
    return conclusion_de(pedido.ruta, error);
  }
  const auto cabecera = disco::leer_cabecera_de(origen, error);
  if (!cabecera || cabecera->id != pedido.id || cabecera->tamano != pedido.tamano) {
    return antivirus::Conclusion::no_se_pudo;
  }
  disco::borrar(pedido.copia, error);
  disco::Archivo copia = disco::Archivo::crear(pedido.copia, error);
  if (!copia.valido()) {
    return conclusion_de(pedido.copia, error);
  }
  const cifrado::Secreto* clave = pedido.clave ? &*pedido.clave : nullptr;
  for (std::uint64_t numero = 0; numero < pedazos_de(cabecera->tamano); ++numero) {
    const auto claro = disco::leer_pedazo(origen, *cabecera, clave, numero, error);
    if (!claro) {
      return conclusion_de(pedido.ruta, error);
    }
    if (!copia.escribir_en(numero * protocolo::kBytesPedazo, claro->bytes(), error)) {
      return conclusion_de(pedido.copia, error);
    }
  }
  if (!copia.asentar()) {
    return antivirus::Conclusion::no_se_pudo;
  }
  return std::nullopt;
}

antivirus::Resultado uno_solo(antivirus::Antivirus& analizador, const antivirus::ArchivoAAnalizar& archivo) {
  std::vector<antivirus::Resultado> resultados;
  if (analizador.analizar({archivo}, resultados) != antivirus::Problema::ninguno || resultados.size() != 1) {
    return antivirus::Resultado{};
  }
  return resultados.front();
}
}

antivirus::Resultado revisar_copia(antivirus::Resultado resultado, const std::wstring& copia) {
  if (resultado.conclusion == antivirus::Conclusion::virus) {
    return resultado;
  }
  unsigned long error = 0;
  disco::Archivo archivo = disco::Archivo::abrir_para_leer(copia, error);
  if (!archivo.valido()) {
    if (disco::lo_comio_windows(copia, error)) {
      return antivirus::Resultado{antivirus::Conclusion::bloqueado_por_windows, std::string()};
    }
    return antivirus::Resultado{antivirus::Conclusion::no_se_pudo, std::string()};
  }
  if (const auto largo = archivo.largo(); largo && *largo > 0) {
    std::array<std::uint8_t, 1> primero{};
    if (!archivo.leer_en(0, primero, error)) {
      if (disco::es_del_antivirus_de_windows(error)) {
        return antivirus::Resultado{antivirus::Conclusion::bloqueado_por_windows, std::string()};
      }
      return antivirus::Resultado{antivirus::Conclusion::no_se_pudo, std::string()};
    }
  }
  return resultado;
}

bool toca_actualizar_la_base(std::uint64_t ahora_ms, std::uint64_t fecha_base_ms, std::uint64_t proxima_ms,
                             bool alguien_en_la_voz) {
  if (ahora_ms < proxima_ms) {
    return false;
  }
  const std::uint64_t edad = fecha_base_ms == 0         ? std::numeric_limits<std::uint64_t>::max()
                             : ahora_ms > fecha_base_ms ? ahora_ms - fecha_base_ms
                                                        : 0;
  if (edad >= kActualizarBaseIgualMs) {
    return true;
  }
  return edad >= kActualizarBaseCadaMs && !alguien_en_la_voz;
}

std::optional<protocolo::HuellaArchivo> huella_de_archivo(const std::wstring& ruta, std::uint64_t tamano) {
  unsigned long error = 0;
  disco::Archivo archivo = disco::Archivo::abrir_para_leer(ruta, error);
  if (!archivo.valido()) {
    return std::nullopt;
  }
  const auto largo = archivo.largo();
  if (!largo || *largo != tamano) {
    return std::nullopt;
  }
  Huella huella;
  std::vector<std::uint8_t> bloque(64 * 1024);
  for (std::uint64_t lugar = 0; lugar < tamano;) {
    const std::size_t n =
        static_cast<std::size_t>(std::min<std::uint64_t>(static_cast<std::uint64_t>(bloque.size()), tamano - lugar));
    if (!archivo.leer_en(lugar, gsl::span<std::uint8_t>(bloque).first(n), error)) {
      return std::nullopt;
    }
    huella.sumar(gsl::span<const std::uint8_t>(bloque).first(n));
    lugar += static_cast<std::uint64_t>(n);
  }
  return huella.terminar();
}

std::optional<BaseParaCompartir> base_para_compartir(const std::wstring& carpeta_base, protocolo::BaseDeVirus cual,
                                                     std::uint32_t version_que_tengo, HuellasDeBase& recordadas) {
  const auto dar = antivirus::base_para_dar(carpeta_base, cual, version_que_tengo);
  if (!dar) {
    return std::nullopt;
  }
  const std::size_t indice = static_cast<std::size_t>(cual);
  if (indice >= recordadas.size()) {
    return std::nullopt;
  }
  HuellaDeBase& recordada = recordadas[indice];
  if (recordada.version != dar->cabecera.version || recordada.tamano != dar->tamano) {
    const auto huella = huella_de_archivo(dar->ruta, dar->tamano);
    if (!huella) {
      return std::nullopt;
    }
    recordada = HuellaDeBase{dar->cabecera.version, dar->tamano, *huella};
  }
  return BaseParaCompartir{dar->ruta, dar->tamano, recordada.huella};
}

void usar_clamav(OpcionesArchivos& opciones, antivirus::Opciones clamav, bool con_freshclam) {
  opciones.antivirus = [clamav](const ContextoDelAntivirus& contexto) -> std::unique_ptr<antivirus::Antivirus> {
    if (!es_ntfs(contexto.carpeta_de_analisis)) {
      return nullptr;
    }
    antivirus::Opciones copia = clamav;
    copia.carpeta_trabajo = contexto.carpeta_de_analisis;
    return antivirus::clamav(std::move(copia), antivirus::entorno_de_la_pc(contexto.alguien_en_la_voz));
  };
  if (con_freshclam) {
    opciones.actualizar_base = [clamav](const ContextoDelAntivirus& contexto,
                                        antivirus::InformeDeActualizacion& informe) {
      antivirus::Opciones copia = clamav;
      copia.carpeta_trabajo = contexto.carpeta_de_analisis;
      return antivirus::actualizar_base(copia, &informe);
    };
  } else {
    opciones.actualizar_base = nullptr;
  }
  opciones.base_de_virus = [carpeta = clamav.carpeta_base, recordadas = std::make_shared<HuellasDeBase>()](
                               protocolo::BaseDeVirus cual, std::uint32_t version) {
    return base_para_compartir(carpeta, cual, version, *recordadas);
  };
}

Archivos::Archivos(OpcionesArchivos opciones, std::function<bool(ServicioBase::Trabajo)> pedir_a_la_base,
                   const red::Despertador& despertar_servidor)
    : opciones_(std::move(opciones)),
      pedir_a_la_base_(std::move(pedir_a_la_base)),
      despertar_servidor_(despertar_servidor),
      analista_(std::make_shared<Analista>()) {
  analista_->fabrica = opciones_.antivirus;
  analista_->actualizar_base = opciones_.actualizar_base;
  analista_->contexto = ContextoDelAntivirus{opciones_.carpeta + kSubcarpetaAnalisis,
                                             [voz = voz_] { return voz->load(std::memory_order_relaxed); }};
  analista_->despertar = &despertador_;
  analista_->estado = &estado_antivirus_;
  analista_->fecha = &fecha_base_;
  analista_->vieja = &vieja_;
  analista_->tanda_archivos = std::max<std::size_t>(1, opciones_.tanda_archivos);
  analista_->tanda_bytes = opciones_.tanda_bytes;
  analista_->espera_para_revisar = opciones_.espera_para_revisar;
}

Archivos::~Archivos() {
  {
    const std::lock_guard<std::mutex> candado(candado_);
    terminar_ = true;
  }
  despertador_.despertar();
  if (hilo_.joinable()) {
    hilo_.join();
  }
  const std::lock_guard<std::mutex> candado(analista_->candado);
  analista_->abandonado = true;
  analista_->cola.clear();
}

bool Archivos::arrancar(std::vector<ArchivoGuardado> guardados, std::optional<cifrado::Boveda> maestra,
                        ReglasDeArchivos reglas, std::vector<Canal> canales) {
  if (!despertador_.ok() || opciones_.carpeta.empty()) {
    return false;
  }
  EntornoDeArchivos entorno;
  entorno.pedir_a_la_base = pedir_a_la_base_;
  entorno.en_mi_hilo = [this](std::function<void(Puesto&)> tarea) { en_mi_hilo(std::move(tarea)); };
  entorno.avisar = [this](NovedadDeArchivos novedad) { avisar(std::move(novedad)); };
  entorno.ahora_ms = milisegundos_de_ahora;
  puesto_ = std::make_unique<Puesto>(opciones_, std::move(entorno));
  con_antivirus_ = reglas.antivirus;
  hilo_ = std::thread([this, guardados = std::move(guardados), maestra = std::move(maestra), reglas,
                       canales = std::move(canales)]() mutable {
    correr(std::move(guardados), std::move(maestra), reglas, std::move(canales));
  });
  return true;
}

void Archivos::entregar(ConexionEntregada conexion) {
  {
    const std::lock_guard<std::mutex> candado(candado_);
    entregadas_.push_back(std::move(conexion));
  }
  despertador_.despertar();
}

void Archivos::permiso(std::uint32_t control, PermisoDeArchivos permiso) {
  en_mi_hilo([control, permiso](Puesto& puesto) { puesto.permiso(control, permiso); });
}

void Archivos::canales(std::vector<Canal> canales) {
  en_mi_hilo([canales = std::move(canales)](Puesto& puesto) mutable { puesto.canales(std::move(canales)); });
}

void Archivos::cerrar(std::uint32_t control) {
  {
    const std::lock_guard<std::mutex> candado(candado_);
    cerrar_controles_.push_back(control);
  }
  despertador_.despertar();
}

void Archivos::reglas(ReglasDeArchivos reglas) {
  en_mi_hilo([this, reglas](Puesto& puesto) {
    con_antivirus_ = reglas.antivirus;
    puesto.reglas(reglas);
  });
}

void Archivos::demora(std::uint32_t ms) {
  en_mi_hilo([ms](Puesto& puesto) { puesto.demora(ms, Reloj::now()); });
}

void Archivos::publicado(const protocolo::IdArchivo& id, bool bien) {
  en_mi_hilo([id, bien](Puesto& puesto) { puesto.publicado(id, bien); });
}

void Archivos::en_mi_hilo(std::function<void(Puesto&)> tarea) {
  {
    const std::lock_guard<std::mutex> candado(candado_);
    tareas_.push_back(std::move(tarea));
  }
  despertador_.despertar();
}

void Archivos::avisar(NovedadDeArchivos novedad) {
  {
    const std::lock_guard<std::mutex> candado(candado_);
    novedades_.push_back(std::move(novedad));
  }
  despertar_servidor_.despertar();
}

std::vector<NovedadDeArchivos> Archivos::novedades() {
  std::deque<NovedadDeArchivos> tomadas;
  {
    const std::lock_guard<std::mutex> candado(candado_);
    tomadas.swap(novedades_);
  }
  return std::vector<NovedadDeArchivos>(std::make_move_iterator(tomadas.begin()),
                                        std::make_move_iterator(tomadas.end()));
}

void Archivos::correr(std::vector<ArchivoGuardado> guardados, std::optional<cifrado::Boveda> maestra,
                      ReglasDeArchivos reglas, std::vector<Canal> canales) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  puesto_->arrancar(std::move(guardados), std::move(maestra), reglas, std::move(canales), milisegundos_de_ahora());
  if (opciones_.antivirus) {
    const std::lock_guard<std::mutex> candado(analista_->candado);
    analista_->trabajando = true;
    std::thread(trabajar, analista_).detach();
  }
  while (tomar_ordenes()) {
    const Instante ahora = Reloj::now();
    for (const auto& abierta : abiertas_) {
      if (!abierta->terminar) {
        avanzar(*abierta, ahora);
      }
    }
    analizar(ahora);
    const Instante proximo = puesto_->revisar(ahora);
    quitar_terminadas();
    pasan_.store(puesto_->pasan_archivos(), std::memory_order_relaxed);
    fd_set lectura;
    fd_set escritura;
    FD_ZERO(&lectura);
    FD_ZERO(&escritura);
    FD_SET(static_cast<SOCKET>(despertador_.socket().get()), &lectura);
    auto espera = std::min(kEsperaMaxima, std::chrono::duration_cast<std::chrono::milliseconds>(proximo - ahora));
    for (const auto& abierta : abiertas_) {
      const auto socket = static_cast<SOCKET>(abierta->socket.get());
      const std::vector<std::uint8_t>* pendiente = puesto_->salida(abierta->id);
      if (abierta->quiere_escribir || abierta->enviado < abierta->enviando.size() ||
          (pendiente != nullptr && !pendiente->empty())) {
        FD_SET(socket, &escritura);
      }
      if (!abierta->quiere_escribir && puesto_->puede_leer(abierta->id, ahora)) {
        FD_SET(socket, &lectura);
      }
      if (abierta->datos_guardados) {
        espera = std::chrono::milliseconds{0};
      }
    }
    espera = std::max(std::chrono::milliseconds{0}, espera);
    timeval tiempo = {};
    tiempo.tv_sec = static_cast<long>(espera.count() / 1000);
    tiempo.tv_usec = static_cast<long>((espera.count() % 1000) * 1000);
    if (select(0, &lectura, &escritura, nullptr, &tiempo) < 0) {
      Sleep(50);
    }
    despertador_.vaciar();
  }
  for (const auto& abierta : abiertas_) {
    puesto_->cerrar(abierta->id);
  }
  abiertas_.clear();
}

bool Archivos::tomar_ordenes() {
  std::deque<std::function<void(Puesto&)>> tareas;
  std::deque<ConexionEntregada> entregadas;
  std::vector<std::uint32_t> cerrar;
  {
    const std::lock_guard<std::mutex> candado(candado_);
    if (terminar_) {
      return false;
    }
    tareas.swap(tareas_);
    entregadas.swap(entregadas_);
    cerrar.swap(cerrar_controles_);
  }
  const Instante ahora = Reloj::now();
  for (ConexionEntregada& entregada : entregadas) {
    const std::uint32_t id = proxima_++;
    if (!entregada.tls || !puesto_->abrir(id, entregada.control, entregada.clave, ip_de_tope(entregada.origen),
                                          entregada.permiso, ahora)) {
      continue;
    }
    auto abierta = std::make_unique<Abierta>();
    abierta->id = id;
    abierta->control = entregada.control;
    abierta->ip = ip_de_tope(entregada.origen);
    abierta->socket = std::move(entregada.socket);
    abierta->tls = std::move(entregada.tls);
    abierta->ensamblador = std::move(entregada.ensamblador);
    abierta->enviando = std::move(entregada.salida);
    const int bufer = opciones_.bufer_de_socket;
    setsockopt(static_cast<SOCKET>(abierta->socket.get()), SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&bufer),
               sizeof(bufer));
    setsockopt(static_cast<SOCKET>(abierta->socket.get()), SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&bufer),
               sizeof(bufer));
    gsl::span<const std::uint8_t> sobrante = entregada.sobrante;
    while (auto marco = abierta->ensamblador.siguiente(sobrante)) {
      puesto_->atender(id, *marco, ahora);
    }
    abierta->terminar = abierta->ensamblador.error();
    abiertas_.push_back(std::move(abierta));
  }
  for (auto& tarea : tareas) {
    tarea(*puesto_);
  }
  for (const std::uint32_t control : cerrar) {
    for (const auto& abierta : abiertas_) {
      if (abierta->control == control) {
        abierta->terminar = true;
      }
    }
  }
  return true;
}

void Archivos::avanzar(Abierta& abierta, Instante ahora) {
  abierta.quiere_escribir = false;
  abierta.datos_guardados = false;
  enviar(abierta);
  std::array<std::uint8_t, 16 * 1024> recibido{};
  int lecturas = 0;
  while (!abierta.terminar && puesto_->puede_leer(abierta.id, ahora)) {
    if (lecturas++ == kLecturasPorVuelta) {
      abierta.datos_guardados = abierta.tls->hay_datos_guardados();
      break;
    }
    std::size_t leidos = 0;
    const auto paso = abierta.tls->leer(recibido, leidos);
    if (paso == cifrado::Paso::listo) {
      gsl::span<const std::uint8_t> datos = gsl::span<const std::uint8_t>(recibido).first(leidos);
      while (auto marco = abierta.ensamblador.siguiente(datos)) {
        puesto_->atender(abierta.id, *marco, ahora);
      }
      if (abierta.ensamblador.error() || puesto_->hay_que_cerrar(abierta.id)) {
        abierta.terminar = true;
      }
      continue;
    }
    if (paso == cifrado::Paso::esperar_escritura) {
      abierta.quiere_escribir = true;
    } else if (paso != cifrado::Paso::esperar_lectura) {
      abierta.terminar = true;
    }
    break;
  }
  for (int vuelta = 0; vuelta < kLecturasPorVuelta && !abierta.terminar; ++vuelta) {
    puesto_->producir(abierta.id, ahora);
    const std::vector<std::uint8_t>* producido = puesto_->salida(abierta.id);
    if (producido == nullptr || producido->empty()) {
      break;
    }
    enviar(abierta);
    if (abierta.quiere_escribir || abierta.enviado < abierta.enviando.size()) {
      break;
    }
  }
  const std::vector<std::uint8_t>* pendiente = puesto_->salida(abierta.id);
  if (puesto_->hay_que_cerrar(abierta.id) && abierta.enviado >= abierta.enviando.size() &&
      (pendiente == nullptr || pendiente->empty())) {
    abierta.terminar = true;
  }
}

void Archivos::enviar(Abierta& abierta) {
  for (;;) {
    if (abierta.enviado >= abierta.enviando.size()) {
      abierta.enviando.clear();
      abierta.enviado = 0;
      std::vector<std::uint8_t>* pendiente = puesto_->salida(abierta.id);
      if (pendiente == nullptr || pendiente->empty()) {
        return;
      }
      abierta.enviando.swap(*pendiente);
    }
    std::size_t escritos = 0;
    const auto paso =
        abierta.tls->escribir(gsl::span<const std::uint8_t>(abierta.enviando).subspan(abierta.enviado), escritos);
    if (paso == cifrado::Paso::listo) {
      abierta.enviado += escritos;
      continue;
    }
    if (paso == cifrado::Paso::esperar_escritura) {
      abierta.quiere_escribir = true;
    } else if (paso != cifrado::Paso::esperar_lectura) {
      abierta.terminar = true;
    }
    return;
  }
}

void Archivos::quitar_terminadas() {
  for (const auto& abierta : abiertas_) {
    if (abierta->terminar) {
      abierta->tls->cerrar();
      puesto_->cerrar(abierta->id);
    }
  }
  abiertas_.erase(std::remove_if(abiertas_.begin(), abiertas_.end(),
                                 [](const std::unique_ptr<Abierta>& abierta) { return abierta->terminar; }),
                  abiertas_.end());
}

void Archivos::analizar(Instante) {
  if (!opciones_.antivirus) {
    return;
  }
  std::vector<Analizado> listos;
  std::optional<BaseDeVirusRevisada> revisada;
  bool arrancar_trabajo = false;
  {
    const std::lock_guard<std::mutex> candado(analista_->candado);
    listos.swap(analista_->listos);
    revisada.swap(analista_->revisada);
    for (auto& pedido : puesto_->para_analizar()) {
      analista_->cola.push_back(std::move(pedido));
    }
    if (static_cast<bool>(opciones_.actualizar_base) && con_antivirus_ && analista_->antivirus &&
        !analista_->actualizar &&
        toca_actualizar_la_base(milisegundos_de_ahora(), fecha_base_.load(std::memory_order_relaxed),
                                analista_->proxima_actualizacion_ms, voz_->load(std::memory_order_relaxed))) {
      analista_->actualizar = true;
    }
    if ((!analista_->cola.empty() || analista_->actualizar) && !analista_->trabajando) {
      analista_->trabajando = true;
      arrancar_trabajo = true;
    }
  }
  if (arrancar_trabajo) {
    std::thread(trabajar, analista_).detach();
  }
  if (!listos.empty()) {
    puesto_->analizados(std::move(listos));
  }
  if (revisada) {
    avisar(std::move(*revisada));
  }
}

void Archivos::crear_antivirus(Analista& analista) {
  if (analista.antivirus || !analista.fabrica) {
    return;
  }
  auto creado = analista.fabrica(analista.contexto);
  const std::lock_guard<std::mutex> candado(analista.candado);
  analista.antivirus = std::move(creado);
}

void Archivos::publicar_estado(Analista& analista) {
  const protocolo::EstadoAntivirus estado =
      analista.antivirus ? analista.antivirus->estado() : protocolo::EstadoAntivirus::sin_caja;
  const std::uint64_t fecha = analista.antivirus ? analista.antivirus->fecha_de_la_base_ms() : 0;
  const std::lock_guard<std::mutex> candado(analista.candado);
  if (!analista.abandonado) {
    analista.estado->store(static_cast<std::uint8_t>(estado), std::memory_order_relaxed);
    analista.fecha->store(fecha, std::memory_order_relaxed);
    analista.despertar->despertar();
  }
}

void Archivos::actualizar(Analista& analista) {
  antivirus::InformeDeActualizacion informe;
  const bool hay = analista.antivirus != nullptr && static_cast<bool>(analista.actualizar_base);
  const antivirus::Actualizacion resultado =
      hay ? analista.actualizar_base(analista.contexto, informe) : antivirus::Actualizacion::fallo;
  const bool bien =
      resultado == antivirus::Actualizacion::al_dia || resultado == antivirus::Actualizacion::actualizada;
  const std::uint64_t ahora = milisegundos_de_ahora();
  {
    const std::lock_guard<std::mutex> candado(analista.candado);
    analista.actualizar = false;
    analista.proxima_actualizacion_ms = ahora + (bien ? kActualizarBaseCadaMs : kReintentarBaseMs);
    analista.revisada = BaseDeVirusRevisada{resultado, bien ? informe.versiones : informe.error};
    if (bien && !analista.abandonado) {
      analista.vieja->store(informe.vieja, std::memory_order_relaxed);
    }
  }
  publicar_estado(analista);
}

void Archivos::trabajar(std::shared_ptr<Analista> analista) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
  for (;;) {
    if (!analista->antivirus && analista->fabrica) {
      crear_antivirus(*analista);
      publicar_estado(*analista);
    }
    std::vector<PedidoDeAnalisis> tanda;
    bool toca_actualizar = false;
    {
      const std::lock_guard<std::mutex> candado(analista->candado);
      std::uint64_t bytes = 0;
      while (!analista->abandonado && !analista->cola.empty() && tanda.size() < analista->tanda_archivos &&
             (tanda.empty() || bytes + analista->cola.front().tamano <= analista->tanda_bytes)) {
        bytes += analista->cola.front().tamano;
        tanda.push_back(std::move(analista->cola.front()));
        analista->cola.pop_front();
      }
      toca_actualizar = tanda.empty() && !analista->abandonado && analista->actualizar;
      if (tanda.empty() && !toca_actualizar) {
        analista->trabajando = false;
        if (!analista->abandonado) {
          analista->despertar->despertar();
        }
        return;
      }
    }
    if (toca_actualizar) {
      actualizar(*analista);
      continue;
    }
    std::vector<Analizado> resultados;
    std::vector<antivirus::ArchivoAAnalizar> copias;
    std::vector<protocolo::IdArchivo> ids;
    for (const PedidoDeAnalisis& pedido : tanda) {
      if (const auto fallo = copiar_para_analizar(pedido)) {
        resultados.push_back(Analizado{pedido.id, antivirus::Resultado{*fallo, {}}});
      } else {
        copias.push_back(antivirus::ArchivoAAnalizar{pedido.copia, pedido.tamano});
        ids.push_back(pedido.id);
      }
    }
    if (!copias.empty()) {
      std::vector<antivirus::Resultado> conclusiones;
      const bool hay = analista->antivirus != nullptr;
      const bool bien = hay && analista->antivirus->analizar(copias, conclusiones) == antivirus::Problema::ninguno &&
                        conclusiones.size() == copias.size();
      std::vector<antivirus::Resultado> de_clamav;
      de_clamav.reserve(copias.size());
      for (std::size_t i = 0; i < copias.size(); ++i) {
        de_clamav.push_back(bien ? conclusiones[i]
                                 : hay && copias.size() > 1 ? uno_solo(*analista->antivirus, copias[i])
                                                            : antivirus::Resultado{});
      }
      if (analista->espera_para_revisar.count() > 0 &&
          std::any_of(de_clamav.begin(), de_clamav.end(), [](const antivirus::Resultado& r) {
            return r.conclusion != antivirus::Conclusion::virus;
          })) {
        std::this_thread::sleep_for(analista->espera_para_revisar);
      }
      for (std::size_t i = 0; i < copias.size(); ++i) {
        resultados.push_back(Analizado{ids[i], revisar_copia(std::move(de_clamav[i]), copias[i].ruta)});
      }
    }
    for (const PedidoDeAnalisis& pedido : tanda) {
      unsigned long error = 0;
      disco::borrar(pedido.copia, error);
    }
    {
      const std::lock_guard<std::mutex> candado(analista->candado);
      for (Analizado& analizado : resultados) {
        analista->listos.push_back(std::move(analizado));
      }
      if (!analista->abandonado) {
        analista->despertar->despertar();
      }
    }
    publicar_estado(*analista);
  }
}

}

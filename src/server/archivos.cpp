#include "server/archivos.h"

#include <algorithm>
#include <chrono>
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
  const auto conclusion_de = [](unsigned long error) {
    return disco::es_del_antivirus_de_windows(error) || disco::no_existe(error) ? antivirus::Conclusion::bloqueado_por_windows
                                                                                 : antivirus::Conclusion::no_se_pudo;
  };
  unsigned long error = 0;
  disco::Archivo origen = disco::Archivo::abrir_para_leer(pedido.ruta, error);
  if (!origen.valido()) {
    return conclusion_de(error);
  }
  const auto cabecera = disco::leer_cabecera_de(origen, error);
  if (!cabecera || cabecera->id != pedido.id || cabecera->tamano != pedido.tamano) {
    return antivirus::Conclusion::no_se_pudo;
  }
  disco::borrar(pedido.copia, error);
  disco::Archivo copia = disco::Archivo::crear(pedido.copia, error);
  if (!copia.valido()) {
    return conclusion_de(error);
  }
  const cifrado::Secreto* clave = pedido.clave ? &*pedido.clave : nullptr;
  for (std::uint64_t numero = 0; numero < pedazos_de(cabecera->tamano); ++numero) {
    const auto claro = disco::leer_pedazo(origen, *cabecera, clave, numero, error);
    if (!claro || !copia.escribir_en(numero * protocolo::kBytesPedazo, claro->bytes(), error)) {
      return conclusion_de(error);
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

Archivos::Archivos(OpcionesArchivos opciones, std::function<bool(ServicioBase::Trabajo)> pedir_a_la_base,
                   const red::Despertador& despertar_servidor)
    : opciones_(std::move(opciones)),
      pedir_a_la_base_(std::move(pedir_a_la_base)),
      despertar_servidor_(despertar_servidor),
      analista_(std::make_shared<Analista>()) {
  analista_->fabrica = opciones_.antivirus;
  analista_->despertar = &despertador_;
  analista_->estado = &estado_antivirus_;
  analista_->fecha = &fecha_base_;
  analista_->tanda_archivos = std::max<std::size_t>(1, opciones_.tanda_archivos);
  analista_->tanda_bytes = opciones_.tanda_bytes;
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
  entorno.avisar = [this](NovedadDeArchivos novedad) {
    {
      const std::lock_guard<std::mutex> candado(candado_);
      novedades_.push_back(std::move(novedad));
    }
    despertar_servidor_.despertar();
  };
  entorno.ahora_ms = milisegundos_de_ahora;
  puesto_ = std::make_unique<Puesto>(opciones_, std::move(entorno));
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
  en_mi_hilo([reglas](Puesto& puesto) { puesto.reglas(reglas); });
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
    if (!entregada.tls || !puesto_->abrir(id, entregada.control, entregada.clave, entregada.origen.ipv4,
                                          entregada.permiso, ahora)) {
      continue;
    }
    auto abierta = std::make_unique<Abierta>();
    abierta->id = id;
    abierta->control = entregada.control;
    abierta->ip = entregada.origen.ipv4;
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
  bool arrancar_trabajo = false;
  {
    const std::lock_guard<std::mutex> candado(analista_->candado);
    listos.swap(analista_->listos);
    for (auto& pedido : puesto_->para_analizar()) {
      analista_->cola.push_back(std::move(pedido));
    }
    if (!analista_->cola.empty() && !analista_->trabajando) {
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
}

void Archivos::trabajar(std::shared_ptr<Analista> analista) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
  for (;;) {
    std::vector<PedidoDeAnalisis> tanda;
    {
      const std::lock_guard<std::mutex> candado(analista->candado);
      std::uint64_t bytes = 0;
      while (!analista->abandonado && !analista->cola.empty() && tanda.size() < analista->tanda_archivos &&
             (tanda.empty() || bytes + analista->cola.front().tamano <= analista->tanda_bytes)) {
        bytes += analista->cola.front().tamano;
        tanda.push_back(std::move(analista->cola.front()));
        analista->cola.pop_front();
      }
    }
    if (!analista->antivirus && analista->fabrica) {
      auto creado = analista->fabrica();
      const std::lock_guard<std::mutex> candado(analista->candado);
      analista->antivirus = std::move(creado);
      if (!analista->abandonado && analista->antivirus) {
        analista->estado->store(static_cast<std::uint8_t>(analista->antivirus->estado()), std::memory_order_relaxed);
        analista->fecha->store(analista->antivirus->fecha_de_la_base_ms(), std::memory_order_relaxed);
      }
    }
    if (tanda.empty()) {
      const std::lock_guard<std::mutex> candado(analista->candado);
      if (analista->abandonado || analista->cola.empty()) {
        analista->trabajando = false;
        if (!analista->abandonado) {
          analista->despertar->despertar();
        }
        return;
      }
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
      for (std::size_t i = 0; i < copias.size(); ++i) {
        antivirus::Resultado resultado = bien ? conclusiones[i]
                                         : hay && copias.size() > 1 ? uno_solo(*analista->antivirus, copias[i])
                                                                    : antivirus::Resultado{};
        resultados.push_back(Analizado{ids[i], std::move(resultado)});
      }
    }
    for (const PedidoDeAnalisis& pedido : tanda) {
      unsigned long error = 0;
      disco::borrar(pedido.copia, error);
    }
    const std::lock_guard<std::mutex> candado(analista->candado);
    for (Analizado& analizado : resultados) {
      analista->listos.push_back(std::move(analizado));
    }
    if (!analista->abandonado) {
      if (analista->antivirus) {
        analista->estado->store(static_cast<std::uint8_t>(analista->antivirus->estado()), std::memory_order_relaxed);
        analista->fecha->store(analista->antivirus->fecha_de_la_base_ms(), std::memory_order_relaxed);
      }
      analista->despertar->despertar();
    }
  }
}

}

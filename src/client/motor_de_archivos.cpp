#include "client/motor_de_archivos.h"

#include <algorithm>
#include <utility>

#include <windows.h>

#include "client/comprimidos.h"
#include "client/descargas.h"
#include "common/antivirus/antivirus.h"
#include "common/utf.h"

namespace ventrik::cliente {

MotorDeArchivos::MotorDeArchivos(OpcionesMotor opciones) : opciones_(std::move(opciones)) {}

Transferencia* MotorDeArchivos::nueva() {
  podar();
  auto lugar = transferencias_.try_emplace(++ultimo_id_).first;
  lugar->second.id = ultimo_id_;
  ++cambios_;
  return &lugar->second;
}

std::size_t MotorDeArchivos::vivas() const {
  return static_cast<std::size_t>(std::count_if(transferencias_.begin(), transferencias_.end(),
                                                [](const auto& par) { return par.second.paso != Paso::hecho; }));
}

Transferencia* MotorDeArchivos::por_pedido(std::uint32_t pedido) {
  if (pedido == 0) {
    return nullptr;
  }
  for (auto& [id, t] : transferencias_) {
    if (t.pedido == pedido && (t.paso == Paso::pidio || t.paso == Paso::pasando || t.paso == Paso::esperando_fin)) {
      return &t;
    }
  }
  return nullptr;
}

const Transferencia* MotorDeArchivos::buscar(std::uint32_t id) const {
  const auto encontrada = transferencias_.find(id);
  return encontrada != transferencias_.end() ? &encontrada->second : nullptr;
}

void MotorDeArchivos::podar() {
  for (;;) {
    std::size_t terminadas = 0;
    std::uint32_t mas_vieja = 0;
    for (const auto& [id, t] : transferencias_) {
      if (t.paso == Paso::hecho && !t.base) {
        ++terminadas;
        mas_vieja = mas_vieja == 0 ? id : mas_vieja;
      }
    }
    if (terminadas <= kMaximoTerminadas) {
      return;
    }
    transferencias_.erase(mas_vieja);
  }
}

void MotorDeArchivos::fallar(Transferencia& t, Falla falla) {
  t.falla = falla;
  t.fase = Fase::fallo;
  t.paso = Paso::hecho;
  ++cambios_;
}

void MotorDeArchivos::soltar(Transferencia& t, bool borrar_parte) {
  t.manija.reset();
  if (borrar_parte && !t.subida && !t.base && !t.ruta.empty()) {
    DeleteFileW((t.ruta + kExtensionParte).c_str());
  }
  t.en_memoria.clear();
  t.en_memoria.shrink_to_fit();
  if (t.paso == Paso::preparar) {
    lectura_de_huella_ = std::vector<std::uint8_t>();
  }
  if (leida_de_ == t.id) {
    leida_de_ = 0;
  }
}

std::uint64_t MotorDeArchivos::espacio_libre() const {
  return opciones_.espacio_libre ? opciones_.espacio_libre(opciones_.carpeta) : espacio_libre_en(opciones_.carpeta);
}

bool MotorDeArchivos::fue_cancelado(std::uint32_t pedido) const {
  return std::find(cancelados_.begin(), cancelados_.end(), pedido) != cancelados_.end();
}

void MotorDeArchivos::cortar(Transferencia& t) {
  por_cancelar_.push_back(t.pedido);
  cancelados_.push_back(t.pedido);
  if (cancelados_.size() > kMaximoCancelados) {
    cancelados_.pop_front();
  }
}

bool MotorDeArchivos::necesita_conexion() const {
  return !por_cancelar_.empty() || !por_confirmar_.empty() ||
         std::any_of(transferencias_.begin(), transferencias_.end(), [](const auto& par) {
           const Paso paso = par.second.paso;
           return paso == Paso::por_pedir || paso == Paso::pidio || paso == Paso::pasando || paso == Paso::esperando_fin;
         });
}

bool MotorDeArchivos::hay_trabajo() const {
  return necesita_conexion() || std::any_of(transferencias_.begin(), transferencias_.end(), [](const auto& par) {
           return par.second.paso == Paso::preparar || par.second.paso == Paso::contrasena;
         });
}

std::vector<VistaDeArchivo> MotorDeArchivos::vistas() const {
  std::vector<VistaDeArchivo> lista;
  for (const auto& [id, t] : transferencias_) {
    if (!t.base) {
      lista.push_back(
          {t.id, t.subida, t.canal, t.archivo, t.nombre, t.tamano, t.hecho, t.fase, t.falla, t.motivo, t.estado, t.ruta,
           t.sin_marca, t.huella});
    }
  }
  return lista;
}

std::vector<std::uint8_t> MotorDeArchivos::tomar_datos(std::uint32_t id) {
  const auto encontrada = transferencias_.find(id);
  if (encontrada == transferencias_.end() || !encontrada->second.base || encontrada->second.fase != Fase::lista) {
    return {};
  }
  std::vector<std::uint8_t> datos = std::move(encontrada->second.en_memoria);
  transferencias_.erase(encontrada);
  ++cambios_;
  return datos;
}

void MotorDeArchivos::estado_del_servidor(const protocolo::EstadoDeArchivo& estado) {
  for (auto& [id, t] : transferencias_) {
    if (t.subida && t.archivo && *t.archivo == estado.archivo) {
      t.estado = estado.estado;
      const auto marca = protocolo::marca_para_mostrar(estado.estado);
      t.fase = protocolo::esta_publicado(marca) ? Fase::lista
               : marca == protocolo::EstadoArchivo::analizando || marca == protocolo::EstadoArchivo::subiendo
                   ? Fase::analizando
                   : Fase::fallo;
      ++cambios_;
    }
  }
}

std::uint32_t MotorDeArchivos::subir(PedidoDeSubida pedido) {
  if (vivas() >= kMaximoTransferencias) {
    return 0;
  }
  Transferencia* t = nueva();
  t->subida = true;
  t->canal = pedido.canal;
  t->nombre = std::move(pedido.nombre);
  t->ruta = std::move(pedido.ruta);
  t->numero = pedido.retomar;
  t->huella_vieja = pedido.huella;
  t->paso = (pedido.pide_contrasena || pedido.preguntar) ? Paso::contrasena : Paso::preparar;
  t->fase = pedido.pide_contrasena ? Fase::contrasena : Fase::preparando;
  return t->id;
}

std::uint32_t MotorDeArchivos::bajar(PedidoDeBajada pedido) {
  for (const auto& [id, t] : transferencias_) {
    if (!t.subida && !t.base && t.paso != Paso::hecho && t.archivo && *t.archivo == pedido.adjunto.id) {
      return id;
    }
  }
  if (vivas() >= kMaximoTransferencias) {
    return 0;
  }
  Transferencia* t = nueva();
  t->archivo = pedido.adjunto.id;
  t->nombre = pedido.adjunto.nombre;
  t->tamano = pedido.adjunto.tamano;
  t->huella = pedido.adjunto.huella;
  t->canal = pedido.canal;
  t->ruta = std::move(pedido.ruta);
  t->paso = Paso::preparar;
  t->fase = Fase::en_cola;
  return t->id;
}

std::uint32_t MotorDeArchivos::bajar_base(protocolo::BaseDeVirus cual, std::uint32_t version_que_tengo) {
  if (vivas() >= kMaximoTransferencias) {
    return 0;
  }
  Transferencia* t = nueva();
  t->base = cual;
  t->version_de_base = version_que_tengo;
  t->paso = Paso::por_pedir;
  t->fase = Fase::en_cola;
  return t->id;
}

void MotorDeArchivos::cancelar(std::uint32_t id) {
  const auto encontrada = transferencias_.find(id);
  if (encontrada == transferencias_.end()) {
    return;
  }
  Transferencia& t = encontrada->second;
  if (t.paso == Paso::pidio || t.paso == Paso::pasando || t.paso == Paso::esperando_fin) {
    cortar(t);
  }
  soltar(t, t.paso != Paso::hecho);
  transferencias_.erase(encontrada);
  ++cambios_;
}

void MotorDeArchivos::con_contrasena(std::uint32_t id, antivirus::Manija trabado, std::uint64_t tamano) {
  const auto encontrada = transferencias_.find(id);
  if (encontrada == transferencias_.end() || encontrada->second.paso != Paso::contrasena) {
    return;
  }
  Transferencia& t = encontrada->second;
  t.manija = std::move(trabado);
  t.con_contrasena = true;
  t.tamano = tamano;
  t.paso = Paso::preparar;
  t.fase = Fase::preparando;
  ++cambios_;
}

void MotorDeArchivos::decidir_contrasena(std::uint32_t id, bool pide) {
  const auto encontrada = transferencias_.find(id);
  if (encontrada == transferencias_.end() || encontrada->second.paso != Paso::contrasena) {
    return;
  }
  Transferencia& t = encontrada->second;
  if (pide) {
    t.paso = Paso::contrasena;
    t.fase = Fase::contrasena;
  } else {
    t.paso = Paso::preparar;
    t.fase = Fase::preparando;
  }
  ++cambios_;
}

void MotorDeArchivos::cambiar(const OpcionesMotor& opciones) { opciones_ = opciones; }

std::optional<std::uint32_t> MotorDeArchivos::por_preparar() const {
  std::optional<std::uint32_t> primero;
  for (const auto& [id, t] : transferencias_) {
    if (t.paso == Paso::preparar) {
      if (!primero) {
        primero = id;
      }
      if (id > preparado_) {
        return id;
      }
    }
  }
  return primero;
}

std::vector<TransferenciaGuardada> MotorDeArchivos::a_medias(const red::Direccion& servidor) const {
  std::vector<TransferenciaGuardada> lista;
  std::size_t subidas = 0;
  std::size_t bajadas = 0;
  for (const auto& [id, t] : transferencias_) {
    const bool pidiendo =
        t.paso == Paso::por_pedir || t.paso == Paso::pidio || t.paso == Paso::pasando || t.paso == Paso::esperando_fin;
    if (t.subida && !t.con_contrasena && pidiendo && subidas < kMaximoSubidasAMedias) {
      ++subidas;
      lista.push_back({servidor, true, t.canal, {}, t.numero.value_or(protocolo::NumeroDeSubida{}), t.nombre, t.tamano,
                       t.huella, a_utf8(t.ruta)});
    } else if (!t.subida && !t.base && t.archivo && t.paso != Paso::hecho && !t.ruta.empty() &&
               bajadas < kMaximoBajadasAMedias) {
      ++bajadas;
      lista.push_back({servidor, false, t.canal, *t.archivo, {}, t.nombre, t.tamano, t.huella, a_utf8(t.ruta)});
    }
  }
  return lista;
}

void MotorDeArchivos::preparar(std::uint32_t id, const std::function<bool()>& seguir) {
  const auto encontrada = transferencias_.find(id);
  if (encontrada == transferencias_.end() || encontrada->second.paso != Paso::preparar) {
    return;
  }
  preparado_ = id;
  if (encontrada->second.subida) {
    preparar_subida(encontrada->second, seguir);
  } else {
    preparar_bajada(encontrada->second, seguir);
  }
}

PasoDeSuma MotorDeArchivos::rehacer_huella(Transferencia& t, std::uint64_t hasta, const std::function<bool()>& seguir) {
  if (t.hecho == 0) {
    t.suma.reiniciar();
  }
  if (t.hecho < hasta) {
    if (!seguir()) {
      t.hecho = 0;
      lectura_de_huella_ = std::vector<std::uint8_t>();
      return PasoDeSuma::cortado;
    }
    const auto n = static_cast<std::size_t>(std::min<std::uint64_t>(kBytesDeLectura, hasta - t.hecho));
    lectura_de_huella_.resize(n);
    if (!leer_tramo(t.manija.get(), t.hecho, lectura_de_huella_)) {
      lectura_de_huella_ = std::vector<std::uint8_t>();
      fallar(t, Falla::disco);
      soltar(t, !t.subida);
      return PasoDeSuma::cortado;
    }
    t.suma.sumar(lectura_de_huella_);
    t.hecho += n;
    ++progreso_;
  }
  if (t.hecho < hasta) {
    return PasoDeSuma::falta;
  }
  lectura_de_huella_ = std::vector<std::uint8_t>();
  return PasoDeSuma::listo;
}

void MotorDeArchivos::preparar_subida(Transferencia& t, const std::function<bool()>& seguir) {
  if (!t.manija) {
    const HANDLE h = CreateFileW(t.ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                 FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
      fallar(t, Falla::disco);
      return;
    }
    t.manija.reset(h);
    const auto largo = largo_de(h);
    if (!largo) {
      fallar(t, Falla::disco);
      return;
    }
    t.tamano = *largo;
  }
  if (t.tamano == 0) {
    fallar(t, Falla::disco);
    return;
  }
  if (!protocolo::es_tamano_de_archivo_valido(t.tamano) || t.tamano > opciones_.tamano_maximo) {
    t.motivo = protocolo::MotivoNegado::demasiado_grande;
    soltar(t, false);
    fallar(t, Falla::rechazada);
    return;
  }
  if (rehacer_huella(t, t.tamano, seguir) != PasoDeSuma::listo) {
    return;
  }
  t.huella = t.suma.terminar();
  t.hecho = 0;
  if (t.huella_vieja && *t.huella_vieja != t.huella) {
    t.numero.reset();
  }
  t.huella_vieja.reset();
  t.paso = Paso::por_pedir;
  t.fase = Fase::en_cola;
  ++cambios_;
}

void MotorDeArchivos::preparar_bajada(Transferencia& t, const std::function<bool()>& seguir) {
  if (!t.manija) {
    if (t.ruta.empty()) {
      const auto ruta = ruta_para_guardar(opciones_.carpeta, t.nombre, existe_archivo);
      if (!ruta) {
        fallar(t, Falla::nombre_invalido);
        return;
      }
      t.ruta = *ruta;
    }
    crear_carpetas(opciones_.carpeta);
    const HANDLE h = CreateFileW((t.ruta + kExtensionParte).c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ,
                                 nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
      fallar(t, Falla::disco);
      return;
    }
    t.manija.reset(h);
    const std::uint64_t desde =
        std::min(largo_de(h).value_or(0), t.tamano) / protocolo::kBytesPedazo * protocolo::kBytesPedazo;
    if (!cortar_en(h, desde)) {
      soltar(t, true);
      fallar(t, Falla::disco);
      return;
    }
  }
  const auto largo = largo_de(t.manija.get());
  if (!largo) {
    soltar(t, false);
    fallar(t, Falla::disco);
    return;
  }
  const std::uint64_t desde = *largo;
  const PasoDeSuma suma = rehacer_huella(t, desde, seguir);
  if (suma == PasoDeSuma::cortado) {
    if (t.paso == Paso::preparar) {
      t.manija.reset();
    }
    return;
  }
  if (suma == PasoDeSuma::falta) {
    return;
  }
  if (espacio_libre() < (t.tamano - desde) + kLibreMinimo) {
    soltar(t, true);
    fallar(t, Falla::sin_espacio);
    return;
  }
  t.enviado = desde;
  t.confirmado = desde;
  t.hecho = desde;
  t.proximo_control = desde + kMirarElDiscoCada;
  t.paso = Paso::por_pedir;
  t.fase = Fase::en_cola;
  ++cambios_;
}

void MotorDeArchivos::conectada(std::uint8_t pedazos_en_vuelo) {
  en_vuelo_ = std::clamp<std::uint8_t>(pedazos_en_vuelo, 1, static_cast<std::uint8_t>(protocolo::kMaximoPedazosEnVuelo));
  conectada_ = true;
  por_cancelar_.clear();
  por_confirmar_.clear();
  cancelados_.clear();
  volver_a_pedir();
}

void MotorDeArchivos::desconectada() {
  conectada_ = false;
  por_cancelar_.clear();
  por_confirmar_.clear();
  cancelados_.clear();
  volver_a_pedir();
}

void MotorDeArchivos::volver_a_pedir() {
  for (auto& [id, t] : transferencias_) {
    if (t.paso != Paso::pidio && t.paso != Paso::pasando && t.paso != Paso::esperando_fin) {
      continue;
    }
    t.paso = Paso::por_pedir;
    t.fase = Fase::en_cola;
    t.pedido = 0;
    if (t.base) {
      t.en_memoria.clear();
      t.enviado = 0;
      t.confirmado = 0;
      t.hecho = 0;
      t.suma.reiniciar();
    } else if (t.subida) {
      t.enviado = t.confirmado;
    } else {
      t.confirmado = t.enviado;
    }
    ++cambios_;
  }
}

bool MotorDeArchivos::mentira(Transferencia* t) {
  if (t != nullptr) {
    soltar(*t, !t->subida);
    fallar(*t, Falla::servidor_miente);
    return false;
  }
  for (auto& [id, una] : transferencias_) {
    if (una.paso == Paso::pidio || una.paso == Paso::pasando || una.paso == Paso::esperando_fin) {
      soltar(una, !una.subida);
      fallar(una, Falla::servidor_miente);
    }
  }
  return false;
}

bool MotorDeArchivos::recibir(const protocolo::Marco& marco) {
  switch (static_cast<protocolo::TipoMensaje>(marco.tipo)) {
    case protocolo::TipoMensaje::subida_aceptada: {
      const auto m = protocolo::leer_mensaje<protocolo::SubidaAceptada>(marco.cuerpo);
      if (!m) {
        return mentira(nullptr);
      }
      Transferencia* t = por_pedido(m->transferencia);
      if (t == nullptr) {
        return fue_cancelado(m->transferencia) || mentira(nullptr);
      }
      if (!t->subida || t->paso != Paso::pidio || m->desde > t->tamano || m->desde % protocolo::kBytesPedazo != 0 ||
          (!t->numero && m->desde != 0)) {
        return mentira(t);
      }
      t->numero = m->numero;
      t->enviado = m->desde;
      t->confirmado = m->desde;
      t->hecho = m->desde;
      t->paso = Paso::pasando;
      t->fase = Fase::pasando;
      ++cambios_;
      return true;
    }
    case protocolo::TipoMensaje::recibido_hasta: {
      const auto m = protocolo::leer_mensaje<protocolo::RecibidoHasta>(marco.cuerpo);
      if (!m) {
        return mentira(nullptr);
      }
      Transferencia* t = por_pedido(m->transferencia);
      if (t == nullptr) {
        return fue_cancelado(m->transferencia) || mentira(nullptr);
      }
      if (!t->subida || t->paso != Paso::pasando || m->hasta <= t->confirmado || m->hasta > t->enviado ||
          (m->hasta % protocolo::kBytesPedazo != 0 && m->hasta != t->tamano)) {
        return mentira(t);
      }
      t->confirmado = m->hasta;
      t->hecho = m->hasta;
      ++progreso_;
      if (t->confirmado == t->tamano) {
        t->paso = Paso::esperando_fin;
      }
      return true;
    }
    case protocolo::TipoMensaje::terminada: {
      const auto m = protocolo::leer_mensaje<protocolo::Terminada>(marco.cuerpo);
      if (!m) {
        return mentira(nullptr);
      }
      Transferencia* t = por_pedido(m->transferencia);
      if (t == nullptr) {
        return fue_cancelado(m->transferencia) || mentira(nullptr);
      }
      if (!t->subida || t->paso != Paso::esperando_fin) {
        return mentira(t);
      }
      t->archivo = m->archivo;
      t->estado = static_cast<std::uint8_t>(protocolo::EstadoArchivo::analizando);
      t->fase = Fase::analizando;
      t->paso = Paso::hecho;
      soltar(*t, false);
      ++cambios_;
      return true;
    }
    case protocolo::TipoMensaje::rechazada: {
      const auto m = protocolo::leer_mensaje<protocolo::Rechazada>(marco.cuerpo);
      if (!m) {
        return mentira(nullptr);
      }
      Transferencia* t = por_pedido(m->transferencia);
      if (t == nullptr) {
        return true;
      }
      t->motivo = m->motivo;
      soltar(*t, !t->subida);
      fallar(*t, Falla::rechazada);
      return true;
    }
    case protocolo::TipoMensaje::bajada_aceptada: {
      const auto m = protocolo::leer_mensaje<protocolo::BajadaAceptada>(marco.cuerpo);
      if (!m) {
        return mentira(nullptr);
      }
      Transferencia* t = por_pedido(m->transferencia);
      if (t == nullptr) {
        return fue_cancelado(m->transferencia) || mentira(nullptr);
      }
      if (t->subida || t->paso != Paso::pidio) {
        return mentira(t);
      }
      if (t->base) {
        if (!protocolo::es_tamano_de_archivo_valido(m->tamano) || m->tamano > antivirus::kMaximoBytesBase ||
            m->desde != 0) {
          return mentira(t);
        }
        t->tamano = m->tamano;
        t->huella = m->huella;
        t->en_memoria.clear();
      } else if (m->tamano != t->tamano || m->huella != t->huella || m->desde != t->enviado ||
                 t->tamano > std::min(opciones_.tamano_maximo, protocolo::kMaximoTamanoArchivo)) {
        return mentira(t);
      }
      t->paso = Paso::pasando;
      t->fase = Fase::pasando;
      ++cambios_;
      if (t->enviado == t->tamano) {
        terminar_bajada(*t);
      }
      return true;
    }
    case protocolo::TipoMensaje::pedazo: {
      auto m = protocolo::leer_mensaje<protocolo::Pedazo>(marco.cuerpo);
      if (!m) {
        return mentira(nullptr);
      }
      return recibir_pedazo(*m);
    }
    default:
      return mentira(nullptr);
  }
}

bool MotorDeArchivos::recibir_pedazo(protocolo::Pedazo& pedazo) {
  Transferencia* t = por_pedido(pedazo.transferencia);
  if (t == nullptr) {
    return fue_cancelado(pedazo.transferencia) || mentira(nullptr);
  }
  if (t->subida || t->paso != Paso::pasando || t->enviado >= t->tamano) {
    return mentira(t);
  }
  const std::uint64_t esperado = std::min<std::uint64_t>(protocolo::kBytesPedazo, t->tamano - t->enviado);
  if (pedazo.desde != t->enviado || pedazo.datos.size() != esperado ||
      (t->enviado - t->confirmado) / protocolo::kBytesPedazo >= en_vuelo_) {
    return mentira(t);
  }
  if (t->base) {
    if (t->en_memoria.size() + pedazo.datos.size() > antivirus::kMaximoBytesBase) {
      return mentira(t);
    }
    t->en_memoria.insert(t->en_memoria.end(), pedazo.datos.begin(), pedazo.datos.end());
  } else if (!escribir_tramo(t->manija.get(), t->enviado, pedazo.datos)) {
    cortar(*t);
    soltar(*t, true);
    fallar(*t, Falla::disco);
    return true;
  }
  t->suma.sumar(pedazo.datos);
  t->enviado += pedazo.datos.size();
  t->hecho = t->enviado;
  ++progreso_;
  if (!t->base && t->enviado >= t->proximo_control) {
    t->proximo_control = t->enviado + kMirarElDiscoCada;
    if (espacio_libre() < kLibreMinimo) {
      cortar(*t);
      soltar(*t, true);
      fallar(*t, Falla::sin_espacio);
      return true;
    }
  }
  if (t->enviado == t->tamano) {
    terminar_bajada(*t);
  }
  return true;
}

void MotorDeArchivos::terminar_bajada(Transferencia& t) {
  por_confirmar_.emplace_back(t.pedido, t.tamano);
  const auto huella = t.suma.terminar();
  if (huella != t.huella) {
    if (!t.reintentada && !t.base) {
      t.reintentada = true;
      if (!cortar_en(t.manija.get(), 0)) {
        soltar(t, true);
        fallar(t, Falla::disco);
        return;
      }
      t.enviado = 0;
      t.confirmado = 0;
      t.hecho = 0;
      t.proximo_control = kMirarElDiscoCada;
      t.paso = Paso::por_pedir;
      t.fase = Fase::en_cola;
      ++cambios_;
      return;
    }
    soltar(t, true);
    fallar(t, Falla::huella_distinta);
    return;
  }
  if (t.base) {
    t.paso = Paso::hecho;
    t.fase = Fase::lista;
    ++cambios_;
    return;
  }
  t.manija.reset();
  const std::wstring parte = t.ruta + kExtensionParte;
  const bool marcado = opciones_.marcar ? opciones_.marcar(parte) : marcar_de_internet(parte);
  if (!existe_archivo(parte)) {
    fallar(t, Falla::windows_lo_bloqueo);
    return;
  }
  std::wstring destino = t.ruta;
  if (!MoveFileExW(parte.c_str(), destino.c_str(), MOVEFILE_WRITE_THROUGH)) {
    const auto otra = ruta_para_guardar(opciones_.carpeta, t.nombre, existe_archivo);
    if (!otra || !MoveFileExW(parte.c_str(), otra->c_str(), MOVEFILE_WRITE_THROUGH)) {
      DeleteFileW(parte.c_str());
      fallar(t, Falla::disco);
      return;
    }
    destino = *otra;
  }
  t.ruta = destino;
  t.sin_marca = !marcado;
  t.paso = Paso::hecho;
  t.fase = Fase::lista;
  ++bajadas_listas_;
  ++cambios_;
}

void MotorDeArchivos::producir(std::vector<std::uint8_t>& salida, velocidad::Cubo& bajada, velocidad::Cubo& subida) {
  if (!conectada_) {
    por_cancelar_.clear();
    por_confirmar_.clear();
    return;
  }
  for (const std::uint32_t pedido : por_cancelar_) {
    static_cast<void>(protocolo::armar_mensaje(protocolo::Cancelar{pedido}, salida));
  }
  for (const auto& [pedido, hasta] : por_confirmar_) {
    static_cast<void>(protocolo::armar_mensaje(protocolo::RecibidoHasta{pedido, hasta}, salida));
  }
  por_cancelar_.clear();
  por_confirmar_.clear();
  pedir(salida);
  confirmar(salida, bajada);
  mandar(salida, subida);
}

void MotorDeArchivos::pedir(std::vector<std::uint8_t>& salida) {
  std::size_t subiendo = 0;
  std::size_t bajando = 0;
  for (const auto& [id, t] : transferencias_) {
    if (t.subida && (t.paso == Paso::pidio || t.paso == Paso::pasando || t.paso == Paso::esperando_fin)) {
      ++subiendo;
    }
    if (!t.subida && (t.paso == Paso::pidio || t.paso == Paso::pasando)) {
      ++bajando;
    }
  }
  for (auto& [id, t] : transferencias_) {
    if (t.paso != Paso::por_pedir || (t.subida ? subiendo >= kSubidasALaVez : bajando >= kBajadasALaVez)) {
      continue;
    }
    t.pedido = ++ultimo_pedido_;
    bool armado = false;
    if (t.subida) {
      protocolo::Subir pedido{};
      pedido.transferencia = t.pedido;
      pedido.canal = t.canal;
      pedido.nombre = t.nombre;
      pedido.tamano = t.tamano;
      pedido.huella = t.huella;
      pedido.con_contrasena = t.con_contrasena;
      pedido.retomar = t.numero;
      armado = protocolo::armar_mensaje(pedido, salida);
    } else if (t.base) {
      armado = protocolo::armar_mensaje(protocolo::PedirBaseDeVirus{t.pedido, *t.base, t.version_de_base}, salida);
    } else {
      armado = protocolo::armar_mensaje(protocolo::Bajar{t.pedido, *t.archivo, t.enviado}, salida);
    }
    if (!armado) {
      fallar(t, Falla::disco);
      continue;
    }
    ++(t.subida ? subiendo : bajando);
    t.paso = Paso::pidio;
    t.fase = Fase::pasando;
    ++cambios_;
  }
}

void MotorDeArchivos::confirmar(std::vector<std::uint8_t>& salida, velocidad::Cubo& bajada) {
  for (auto& [id, t] : transferencias_) {
    if (t.subida || t.paso != Paso::pasando || t.enviado <= t.confirmado) {
      continue;
    }
    std::uint64_t hasta = t.enviado;
    const std::uint64_t puede = velocidad::cuanto_puedo(bajada);
    if (puede < hasta - t.confirmado) {
      hasta = t.confirmado + puede / protocolo::kBytesPedazo * protocolo::kBytesPedazo;
    }
    if (hasta <= t.confirmado) {
      continue;
    }
    velocidad::gastar(bajada, hasta - t.confirmado);
    static_cast<void>(protocolo::armar_mensaje(protocolo::RecibidoHasta{t.pedido, hasta}, salida));
    t.confirmado = hasta;
  }
}

void MotorDeArchivos::mandar(std::vector<std::uint8_t>& salida, velocidad::Cubo& subida) {
  for (auto& [id, t] : transferencias_) {
    if (!t.subida || t.paso != Paso::pasando) {
      continue;
    }
    while (salida.size() < kSalidaMaxima && t.enviado < t.tamano &&
           (t.enviado - t.confirmado) / protocolo::kBytesPedazo < en_vuelo_) {
      const std::uint64_t largo = std::min<std::uint64_t>(protocolo::kBytesPedazo, t.tamano - t.enviado);
      if (velocidad::cuanto_puedo(subida) < largo) {
        break;
      }
      if (leida_de_ != t.id || t.enviado < desde_lectura_ || t.enviado + largo > desde_lectura_ + lectura_.size()) {
        lectura_.resize(static_cast<std::size_t>(std::min<std::uint64_t>(kBytesDeLectura, t.tamano - t.enviado)));
        if (!leer_tramo(t.manija.get(), t.enviado, lectura_)) {
          cortar(t);
          soltar(t, false);
          fallar(t, Falla::disco);
          break;
        }
        desde_lectura_ = t.enviado;
        leida_de_ = t.id;
      }
      protocolo::Pedazo pedazo;
      pedazo.transferencia = t.pedido;
      pedazo.desde = t.enviado;
      const auto desde = lectura_.begin() + static_cast<std::ptrdiff_t>(t.enviado - desde_lectura_);
      pedazo.datos.assign(desde, desde + static_cast<std::ptrdiff_t>(largo));
      if (!protocolo::armar_mensaje(pedazo, salida)) {
        cortar(t);
        soltar(t, false);
        fallar(t, Falla::disco);
        break;
      }
      velocidad::gastar(subida, largo);
      t.enviado += largo;
      ++progreso_;
    }
  }
}

velocidad::Microsegundos MotorDeArchivos::espera(const velocidad::Cubo& bajada, const velocidad::Cubo& subida) const {
  if (!conectada_) {
    return 0;
  }
  velocidad::Microsegundos menor = 0;
  const auto anotar = [&menor](velocidad::Microsegundos candidata) {
    if (candidata > 0 && (menor == 0 || candidata < menor)) {
      menor = candidata;
    }
  };
  for (const auto& [id, t] : transferencias_) {
    if (t.paso != Paso::pasando) {
      continue;
    }
    if (!t.subida && t.enviado > t.confirmado && velocidad::cuanto_puedo(bajada) < protocolo::kBytesPedazo) {
      anotar(velocidad::espera_para(bajada, protocolo::kBytesPedazo));
    }
    if (t.subida && t.enviado < t.tamano && (t.enviado - t.confirmado) / protocolo::kBytesPedazo < en_vuelo_) {
      const std::uint64_t largo = std::min<std::uint64_t>(protocolo::kBytesPedazo, t.tamano - t.enviado);
      if (velocidad::cuanto_puedo(subida) < largo) {
        anotar(velocidad::espera_para(subida, largo));
      }
    }
  }
  return menor;
}

}

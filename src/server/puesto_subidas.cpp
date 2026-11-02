#include "server/archivos.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "common/cifrado/inicio.h"
#include "common/tipos_de_archivo.h"

namespace ventrik::servidor {
namespace {
using protocolo::EstadoArchivo;
using protocolo::MotivoNegado;
using protocolo::TipoMensaje;

constexpr std::uint64_t kUnaHora = 60ull * 60 * 1000;
constexpr std::size_t kPedazosPorVuelta = 16;

template <typename Duracion>
std::uint64_t ms_de(Duracion duracion) {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(duracion).count());
}

template <std::size_t N>
bool al_azar(std::array<std::uint8_t, N>& destino) {
  return cifrado::aleatorio(nullptr, destino.data(), destino.size()) == 0;
}

template <std::size_t N>
bool iguales_en_tiempo_fijo(const std::array<std::uint8_t, N>& a, const std::array<std::uint8_t, N>& b) {
  std::uint8_t diferencia = 0;
  for (std::size_t i = 0; i < N; ++i) {
    diferencia = static_cast<std::uint8_t>(diferencia | (a[i] ^ b[i]));
  }
  return diferencia == 0;
}

template <typename Mensaje>
std::optional<Mensaje> leido(const protocolo::Marco& marco) {
  return protocolo::leer_mensaje<Mensaje>(marco.cuerpo);
}
}

void Puesto::atender(std::uint32_t numero_conexion, const protocolo::Marco& marco, Instante ahora) {
  const auto encontrada = conexiones_.find(numero_conexion);
  if (encontrada == conexiones_.end() || encontrada->second.cerrar) {
    return;
  }
  Conexion& conexion = encontrada->second;
  conexion.ultimo_uso = ahora;
  if (!protocolo::es_de_archivos_del_programa(marco.tipo) || conexion.permiso.restringida) {
    conexion.cerrar = true;
    return;
  }
  switch (static_cast<TipoMensaje>(marco.tipo)) {
    case TipoMensaje::subir:
      if (const auto pedido = leido<protocolo::Subir>(marco)) {
        if (pedido->retomar) {
          retomar(conexion, *pedido, ahora);
        } else {
          subir(conexion, *pedido, ahora);
        }
        return;
      }
      break;
    case TipoMensaje::pedazo:
      if (auto pedido = leido<protocolo::Pedazo>(marco)) {
        pedazo(conexion, *pedido, ahora);
        return;
      }
      break;
    case TipoMensaje::recibido_hasta:
      if (const auto pedido = leido<protocolo::RecibidoHasta>(marco)) {
        recibido_hasta(conexion, *pedido);
        return;
      }
      break;
    case TipoMensaje::bajar:
      if (const auto pedido = leido<protocolo::Bajar>(marco)) {
        bajar(conexion, *pedido, ahora);
        return;
      }
      break;
    case TipoMensaje::cancelar:
      if (const auto pedido = leido<protocolo::Cancelar>(marco)) {
        cancelar(conexion, pedido->transferencia);
        return;
      }
      break;
    case TipoMensaje::pedir_base_de_virus:
      if (const auto pedido = leido<protocolo::PedirBaseDeVirus>(marco)) {
        pedir_base(conexion, *pedido, ahora);
        return;
      }
      break;
    default:
      break;
  }
  conexion.cerrar = true;
}

std::optional<protocolo::MotivoNegado> Puesto::revisar_lugar(const Conexion& conexion, std::uint64_t tamano,
                                                             std::uint64_t ahora_ms) {
  if (archivos_.size() >= opciones_.maximo_archivos) {
    return MotivoNegado::lleno;
  }
  std::uint64_t de_la_persona = 0;
  std::uint64_t guardado = 0;
  for (const auto& [id, archivo] : archivos_) {
    if (archivo.estado != EstadoArchivo::por_borrar && archivo.estado != EstadoArchivo::ya_no_esta) {
      guardado += archivo.tamano;
      de_la_persona += archivo.autor == conexion.clave ? archivo.tamano : 0;
    }
  }
  const std::uint64_t cuota =
      es_identidad_nueva(conexion, ahora_ms) ? opciones_.bytes_por_persona_nueva : opciones_.bytes_por_persona;
  if (de_la_persona + tamano > cuota) {
    return MotivoNegado::cuota;
  }
  std::uint64_t libre = 0;
  std::uint64_t total = 0;
  const bool medido = opciones_.medir_disco ? opciones_.medir_disco(libre, total)
                                            : disco::medir_disco(opciones_.carpeta, libre, total);
  if (!medido) {
    return MotivoNegado::sin_espacio;
  }
  const std::uint64_t tope = std::min(opciones_.maximo_guardado, total / 100 * opciones_.por_ciento_del_disco);
  if (guardado + tamano > tope) {
    return MotivoNegado::sin_espacio;
  }
  std::uint64_t reservado = 0;
  for (const auto& [numero, otra] : conexiones_) {
    for (const Transferencia& una : otra.transferencias) {
      reservado += una.subida ? una.tamano - std::min(una.tamano, una.siguiente) : 0;
    }
  }
  if (libre < reservado + tamano + opciones_.libre_minimo) {
    return MotivoNegado::sin_espacio;
  }
  return std::nullopt;
}

bool Puesto::cuarentena_llena(std::uint64_t tamano) const {
  std::uint64_t bytes = 0;
  std::size_t cuantos = 0;
  for (const auto& par : archivos_) {
    if (par.second.en_cuarentena) {
      bytes += par.second.tamano;
      ++cuantos;
    }
  }
  return cuantos >= opciones_.cuarentena_archivos || bytes + tamano > opciones_.cuarentena_bytes;
}

void Puesto::subir(Conexion& conexion, const protocolo::Subir& pedido, Instante ahora) {
  const std::uint64_t ahora_ms = entorno_.ahora_ms();
  Autor& autor = autores_[conexion.clave];
  const bool nueva = es_identidad_nueva(conexion, ahora_ms);
  const auto rechazo = [&]() -> std::optional<MotivoNegado> {
    if (buscar(conexion, pedido.transferencia) != nullptr) {
      return MotivoNegado::demasiados_a_la_vez;
    }
    if (autor.sin_subir_hasta_ms > ahora_ms) {
      return MotivoNegado::subidas_bloqueadas;
    }
    if (const auto motivo = puede_escribir(conexion.permiso.persona, canales_, pedido.canal)) {
      return motivo;
    }
    if (reglas_.config.tamano >= protocolo::kTamanosMaximos.size() ||
        pedido.tamano > protocolo::kTamanosMaximos[reglas_.config.tamano]) {
      return MotivoNegado::demasiado_grande;
    }
    if (!tipos::es_nombre_de_archivo_valido(pedido.nombre)) {
      return MotivoNegado::texto_invalido;
    }
    if (tipos::es_tipo_prohibido(pedido.nombre)) {
      return MotivoNegado::tipo_no_aceptado;
    }
    if (pedido.con_contrasena && reglas_.rechaza_comprimidos) {
      return MotivoNegado::comprimidos_rechazados;
    }
    const std::size_t por_persona = nueva ? opciones_.subidas_por_persona_nueva : opciones_.subidas_por_persona;
    if (contar(true, &conexion.clave, nullptr) >= por_persona ||
        contar(true, nullptr, &conexion.ip) >= opciones_.subidas_por_ip ||
        contar(true, nullptr, nullptr) >= opciones_.subidas_en_total) {
      return MotivoNegado::demasiados_a_la_vez;
    }
    while (!autor.subidas_ms.empty() && autor.subidas_ms.front() + kUnaHora <= ahora_ms) {
      autor.subidas_ms.pop_front();
    }
    if (autor.subidas_ms.size() >= (nueva ? opciones_.subidas_por_hora_nueva : opciones_.subidas_por_hora)) {
      return MotivoNegado::demasiado_rapido;
    }
    if (cuarentena_llena(pedido.tamano)) {
      return MotivoNegado::cuarentena_llena;
    }
    return revisar_lugar(conexion, pedido.tamano, ahora_ms);
  }();
  if (rechazo) {
    rechazar(conexion, pedido.transferencia, *rechazo);
    return;
  }
  const std::size_t a_medias = nueva ? opciones_.a_medias_por_persona_nueva : opciones_.a_medias_por_persona;
  const auto en_uso = [this](const protocolo::IdArchivo& id) {
    return std::any_of(conexiones_.begin(), conexiones_.end(), [&id](const auto& otra) {
      return std::any_of(otra.second.transferencias.begin(), otra.second.transferencias.end(),
                         [&id](const Transferencia& una) { return una.id == id; });
    });
  };
  for (;;) {
    std::size_t cuantas = 0;
    Guardado* mas_vieja = nullptr;
    for (auto& [id, archivo] : archivos_) {
      if (archivo.estado == EstadoArchivo::subiendo && archivo.autor == conexion.clave) {
        ++cuantas;
        if (!en_uso(id) && (mas_vieja == nullptr || archivo.creado_ms < mas_vieja->creado_ms)) {
          mas_vieja = &archivo;
        }
      }
    }
    if (cuantas < a_medias) {
      break;
    }
    if (mas_vieja == nullptr) {
      rechazar(conexion, pedido.transferencia, MotivoNegado::demasiados_a_la_vez);
      return;
    }
    por_borrar(*mas_vieja);
  }
  protocolo::IdArchivo id{};
  protocolo::NumeroDeSubida numero{};
  do {
    if (!al_azar(id) || !al_azar(numero)) {
      rechazar(conexion, pedido.transferencia, MotivoNegado::lleno);
      return;
    }
  } while (archivos_.count(id) != 0);
  const bool cifrar = reglas_.cifrar && maestra_.has_value();
  auto clave = cifrar ? clave_de(id) : std::nullopt;
  if (cifrar && !clave) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::lleno);
    return;
  }
  unsigned long error = 0;
  disco::Archivo archivo_en_disco = disco::Archivo::crear(ruta_de(id), error);
  const CabeceraAlmacen cabecera{cifrar, pedido.tamano, id};
  if (!archivo_en_disco.valido() || !archivo_en_disco.escribir_en(0, armar_cabecera(cabecera), error)) {
    archivo_en_disco.cerrar();
    unsigned long otro = 0;
    disco::borrar(ruta_de(id), otro);
    rechazar(conexion, pedido.transferencia,
             disco::es_del_antivirus_de_windows(error) ? MotivoNegado::tipo_no_aceptado : MotivoNegado::sin_espacio);
    return;
  }
  Guardado nuevo;
  nuevo.id = id;
  nuevo.canal = pedido.canal;
  nuevo.autor = conexion.clave;
  nuevo.tamano = pedido.tamano;
  nuevo.estado = EstadoArchivo::subiendo;
  nuevo.cifrado = cifrar;
  nuevo.retomar = numero;
  nuevo.creado_ms = ahora_ms;
  nuevo.cambiado_ms = ahora_ms;
  nuevo.datos = DatosDelArchivo{pedido.nombre, protocolo::TipoArchivo::otro, pedido.huella, pedido.con_contrasena};
  if (!guardar_en_base(nuevo)) {
    archivo_en_disco.cerrar();
    unsigned long otro = 0;
    disco::borrar(ruta_de(id), otro);
    rechazar(conexion, pedido.transferencia, MotivoNegado::lleno);
    return;
  }
  archivos_[id] = std::move(nuevo);
  autor.subidas_ms.push_back(ahora_ms);
  Transferencia subida;
  subida.numero = pedido.transferencia;
  subida.subida = true;
  subida.id = id;
  subida.tamano = pedido.tamano;
  subida.cabecera = cabecera;
  subida.archivo = std::move(archivo_en_disco);
  subida.clave = std::move(clave);
  subida.huella = std::make_unique<Huella>();
  subida.esperada = pedido.huella;
  subida.ventana_desde = ahora;
  conexion.transferencias.push_back(std::move(subida));
  responder(conexion, protocolo::SubidaAceptada{pedido.transferencia, numero, 0});
}

void Puesto::retomar(Conexion& conexion, const protocolo::Subir& pedido, Instante ahora) {
  const std::uint64_t ahora_ms = entorno_.ahora_ms();
  if (buscar(conexion, pedido.transferencia) != nullptr) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::demasiados_a_la_vez);
    return;
  }
  Guardado* encontrado = nullptr;
  for (auto& [id, archivo] : archivos_) {
    if (archivo.estado == EstadoArchivo::subiendo && archivo.retomar &&
        iguales_en_tiempo_fijo(*archivo.retomar, *pedido.retomar)) {
      encontrado = &archivo;
    }
  }
  if (encontrado == nullptr) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::no_existe);
    return;
  }
  Guardado& archivo = *encontrado;
  if (archivo.autor != conexion.clave) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::sin_permiso);
    return;
  }
  if (archivo.tamano != pedido.tamano || archivo.datos.huella != pedido.huella) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::no_existe);
    return;
  }
  if (const auto motivo = puede_escribir(conexion.permiso.persona, canales_, archivo.canal)) {
    rechazar(conexion, pedido.transferencia, *motivo);
    return;
  }
  if (autores_[conexion.clave].sin_subir_hasta_ms > ahora_ms) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::subidas_bloqueadas);
    return;
  }
  if (reglas_.config.tamano >= protocolo::kTamanosMaximos.size() ||
      archivo.tamano > protocolo::kTamanosMaximos[reglas_.config.tamano]) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::demasiado_grande);
    return;
  }
  if (archivo.datos.con_contrasena && reglas_.rechaza_comprimidos) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::comprimidos_rechazados);
    return;
  }
  if (cuarentena_llena(archivo.tamano)) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::cuarentena_llena);
    return;
  }
  for (auto& [numero_conexion, otra] : conexiones_) {
    for (std::size_t i = otra.transferencias.size(); i-- > 0;) {
      if (otra.transferencias[i].id == archivo.id) {
        soltar(otra, otra.transferencias[i], false);
      }
    }
  }
  const std::size_t por_persona =
      es_identidad_nueva(conexion, ahora_ms) ? opciones_.subidas_por_persona_nueva : opciones_.subidas_por_persona;
  if (contar(true, &conexion.clave, nullptr) >= por_persona ||
      contar(true, nullptr, &conexion.ip) >= opciones_.subidas_por_ip ||
      contar(true, nullptr, nullptr) >= opciones_.subidas_en_total) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::demasiados_a_la_vez);
    return;
  }
  unsigned long error = 0;
  disco::Archivo archivo_en_disco = disco::Archivo::abrir_para_seguir(ruta_de(archivo.id), error);
  const auto cabecera = archivo_en_disco.valido() ? disco::leer_cabecera_de(archivo_en_disco, error) : std::nullopt;
  const auto largo = archivo_en_disco.largo();
  if (!cabecera || !largo || cabecera->id != archivo.id || cabecera->tamano != archivo.tamano) {
    const bool sin_archivo = !archivo_en_disco.valido() && !disco::no_existe(error);
    archivo_en_disco.cerrar();
    if (sin_archivo) {
      rechazar(conexion, pedido.transferencia, MotivoNegado::sin_espacio);
      return;
    }
    por_borrar(archivo);
    rechazar(conexion, pedido.transferencia, MotivoNegado::no_existe);
    return;
  }
  auto clave = cabecera->cifrado ? clave_de(archivo.id) : std::nullopt;
  if (cabecera->cifrado && !clave) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::lleno);
    return;
  }
  const std::uint64_t enteros = pedazos_enteros_en_disco(cabecera->cifrado, archivo.tamano, *largo);
  if (!archivo_en_disco.cortar_en(lugar_del_pedazo(cabecera->cifrado, enteros))) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::sin_espacio);
    return;
  }
  Transferencia subida;
  subida.numero = pedido.transferencia;
  subida.subida = true;
  subida.rehaciendo = true;
  subida.id = archivo.id;
  subida.tamano = archivo.tamano;
  subida.confirmado = std::min(archivo.tamano, enteros * protocolo::kBytesPedazo);
  subida.cabecera = *cabecera;
  subida.archivo = std::move(archivo_en_disco);
  subida.clave = std::move(clave);
  subida.huella = std::make_unique<Huella>();
  subida.esperada = archivo.datos.huella;
  subida.ventana_desde = ahora;
  archivo.cambiado_ms = ahora_ms;
  conexion.transferencias.push_back(std::move(subida));
  rehacer_huella(conexion, conexion.transferencias.back());
}

void Puesto::rehacer_huella(Conexion& conexion, Transferencia& subida) {
  for (std::size_t vuelta = 0; vuelta < kPedazosPorVuelta && subida.siguiente < subida.confirmado; ++vuelta) {
    const std::uint64_t numero = subida.siguiente / protocolo::kBytesPedazo;
    unsigned long error = 0;
    const auto claro =
        disco::leer_pedazo(subida.archivo, subida.cabecera, subida.clave ? &*subida.clave : nullptr, numero, error);
    if (!claro) {
      subida.confirmado = subida.siguiente;
      subida.archivo.cortar_en(lugar_del_pedazo(subida.cabecera.cifrado, numero));
      break;
    }
    subida.huella->sumar(claro->bytes());
    if (subida.primeros.size() < tipos::kBytesParaReconocer) {
      const std::size_t faltan = tipos::kBytesParaReconocer - subida.primeros.size();
      const auto bytes = claro->bytes().first(std::min(faltan, claro->size()));
      subida.primeros.insert(subida.primeros.end(), bytes.begin(), bytes.end());
    }
    subida.siguiente += claro->size();
  }
  if (subida.siguiente < subida.confirmado) {
    return;
  }
  subida.rehaciendo = false;
  if (subida.siguiente == subida.tamano) {
    terminar_subida(conexion, subida);
    return;
  }
  const auto archivo = archivos_.find(subida.id);
  if (archivo == archivos_.end() || !archivo->second.retomar) {
    const std::uint32_t numero = subida.numero;
    soltar(conexion, subida, false);
    rechazar(conexion, numero, MotivoNegado::no_existe);
    return;
  }
  responder(conexion, protocolo::SubidaAceptada{subida.numero, *archivo->second.retomar, subida.siguiente});
}

void Puesto::pedazo(Conexion& conexion, protocolo::Pedazo& pedido, Instante ahora) {
  Transferencia* subida = buscar(conexion, pedido.transferencia);
  if (subida == nullptr) {
    return;
  }
  const std::uint64_t numero = pedido.desde / protocolo::kBytesPedazo;
  if (!subida->subida || subida->rehaciendo || pedido.desde != subida->siguiente ||
      pedido.datos.size() != largo_del_pedazo(subida->tamano, numero)) {
    conexion.cerrar = true;
    return;
  }
  const auto encontrado = archivos_.find(subida->id);
  if (encontrado == archivos_.end() || encontrado->second.estado != EstadoArchivo::subiendo) {
    const std::uint32_t transferencia = subida->numero;
    soltar(conexion, *subida, false);
    rechazar(conexion, transferencia, MotivoNegado::no_existe);
    return;
  }
  Guardado& archivo = encontrado->second;
  velocidad::gastar(cubo_, pedido.datos.size());
  bytes_del_segundo_ += pedido.datos.size();
  subida->bytes_en_ventana += pedido.datos.size();
  unsigned long error = 0;
  if (!disco::escribir_pedazo(subida->archivo, subida->cabecera, subida->clave ? &*subida->clave : nullptr, numero,
                              pedido.datos, error)) {
    const std::uint32_t transferencia = subida->numero;
    soltar(conexion, *subida, false);
    if (disco::es_del_antivirus_de_windows(error)) {
      rechazar(conexion, transferencia, MotivoNegado::tipo_no_aceptado);
      bloquear(archivo, EstadoArchivo::bloqueado_por_windows, "Windows");
    } else {
      rechazar(conexion, transferencia, MotivoNegado::sin_espacio);
    }
    return;
  }
  subida->huella->sumar(pedido.datos);
  if (subida->primeros.size() < tipos::kBytesParaReconocer) {
    const std::size_t faltan = tipos::kBytesParaReconocer - subida->primeros.size();
    subida->primeros.insert(subida->primeros.end(), pedido.datos.begin(),
                            pedido.datos.begin() + static_cast<std::ptrdiff_t>(std::min(faltan, pedido.datos.size())));
  }
  subida->siguiente += pedido.datos.size();
  subida->ventana_desde = subida->ventana_desde == Instante{} ? ahora : subida->ventana_desde;
  archivo.cambiado_ms = entorno_.ahora_ms();
  responder(conexion, protocolo::RecibidoHasta{subida->numero, subida->siguiente});
  if (subida->siguiente == subida->tamano) {
    terminar_subida(conexion, *subida);
  }
}

void Puesto::terminar_subida(Conexion& conexion, Transferencia& subida) {
  const protocolo::HuellaArchivo huella = subida.huella->terminar();
  subida.archivo.asentar();
  subida.archivo.cerrar();
  const std::uint32_t numero = subida.numero;
  const auto encontrado = archivos_.find(subida.id);
  if (encontrado == archivos_.end()) {
    soltar(conexion, subida, false);
    rechazar(conexion, numero, MotivoNegado::no_existe);
    return;
  }
  Guardado& archivo = encontrado->second;
  if (huella != subida.esperada) {
    soltar(conexion, subida, true);
    rechazar(conexion, numero, MotivoNegado::huella_distinta);
    return;
  }
  const tipos::Reconocido reconocido = tipos::reconocer(subida.primeros);
  const tipos::Contrasena contrasena = tipos::contrasena_por_cabecera(reconocido.real, subida.primeros);
  const bool comprimido = tipos::es_comprimido(reconocido.real);
  if (reglas_.rechaza_comprimidos && comprimido &&
      (contrasena == tipos::Contrasena::si ||
       (contrasena == tipos::Contrasena::no_se_sabe && archivo.datos.con_contrasena))) {
    soltar(conexion, subida, true);
    rechazar(conexion, numero, MotivoNegado::comprimidos_rechazados);
    return;
  }
  archivo.datos.nombre = tipos::con_extension_real(archivo.datos.nombre, reconocido.real);
  archivo.datos.tipo = reconocido.tipo;
  archivo.datos.con_contrasena = archivo.datos.con_contrasena && comprimido && contrasena != tipos::Contrasena::no;
  archivo.estado = EstadoArchivo::analizando;
  archivo.retomar.reset();
  archivo.cambiado_ms = entorno_.ahora_ms();
  guardar_en_base(archivo);
  soltar(conexion, subida, false);
  responder(conexion, protocolo::Terminada{numero, archivo.id});
  avisar_al_autor(archivo, EstadoArchivo::analizando);
  decidir(archivo);
}

void Puesto::cancelar(Conexion& conexion, std::uint32_t numero) {
  if (Transferencia* transferencia = buscar(conexion, numero)) {
    soltar(conexion, *transferencia, transferencia->subida);
  }
}

}

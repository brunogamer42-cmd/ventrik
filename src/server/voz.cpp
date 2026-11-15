#include "server/voz.h"

#include <algorithm>

#include "common/cifrado/inicio.h"
#include "common/pendiente.h"
#include "common/protocol/relay.h"

extern "C" {
#include <mbedtls/constant_time.h>
}

VENTRIK_PENDIENTE("voz y saludos TLS en el mismo hilo de red: un hilo por nucleo en la etapa 8")

namespace ventrik::servidor {
namespace {
constexpr int kLecturasPorDatagrama = 8;

constexpr std::size_t kCabeceraDtls = 13;
constexpr std::uint8_t kAviso = 21;
constexpr std::uint8_t kDatos = 23;

bool solo_datos_cifrados(gsl::span<const std::uint8_t> datagrama) {
  while (!datagrama.empty()) {
    if (datagrama.size() < kCabeceraDtls || (datagrama[0] != kDatos && datagrama[0] != kAviso) ||
        datagrama[3] != 0 || datagrama[4] != 1) {
      return false;
    }
    const std::size_t largo = kCabeceraDtls + (std::size_t{datagrama[11]} << 8 | datagrama[12]);
    if (largo > datagrama.size()) {
      return false;
    }
    datagrama = datagrama.subspan(largo);
  }
  return true;
}

}

Voz::Voz(OpcionesVoz opciones, cifrado::EnviarDatagrama enviar)
    : opciones_(opciones),
      enviar_(std::move(enviar)),
      con_numero_([this](const red::Direccion& destino, gsl::span<const std::uint8_t> registro) {
        if (en_curso_ != nullptr && protocolo::poner_numero(en_curso_->numero, registro, salida_)) {
          enviar_(destino, salida_);
        }
      }),
      cubeta_escucha_(opciones_.rafaga_escucha, opciones_.escucha_por_segundo) {
  for (std::size_t cual = 0; cual < configs_.size(); ++cual) {
    configs_[cual] = cifrado::ConfigTls::para_voz_servidor(
        [this](cifrado::SesionTls& sesion, gsl::span<const std::uint8_t> identidad) { return elegir(sesion, identidad); },
        static_cast<Algoritmo>(cual));
  }
}

void Voz::ajustar(std::chrono::seconds rotacion, Algoritmo algoritmo, bool fija, Instante ahora) {
  const bool achica = rotacion < opciones_.rotacion;
  opciones_.rotacion = rotacion;
  fija_ = fija;
  const std::size_t elegido = static_cast<std::size_t>(algoritmo) % configs_.size();
  if (elegido != algoritmo_) {
    algoritmo_ = elegido;
    escucha_.reset();
  }
  for (auto& persona : personas_) {
    persona.rotar_en = achica ? std::min(persona.rotar_en, proxima_rotacion(ahora)) : persona.rotar_en;
  }
}

Instante Voz::proxima_rotacion(Instante ahora) const {
  unsigned char azar = 0;
  cifrado::aleatorio(nullptr, &azar, 1);
  const auto periodo = std::chrono::duration_cast<std::chrono::milliseconds>(opciones_.rotacion);
  return ahora + periodo * 9 / 10 + periodo * azar / 1275;
}

std::optional<protocolo::ClaveVoz> Voz::renovar(std::uint32_t id, Instante ahora,
                                                const Derivar& derivar) {
  Persona* persona = buscar(id);
  const auto clave = persona != nullptr ? nueva_clave(*persona, ahora, derivar) : std::nullopt;
  if (!clave) {
    baja(id);
  }
  return clave;
}

void Voz::mover(std::uint32_t id, std::uint32_t canal) {
  if (Persona* persona = buscar(id)) {
    persona->canal = canal;
  }
}

void Voz::silencio(std::uint32_t id, std::uint8_t valor) {
  if (Persona* persona = buscar(id)) {
    persona->silencio = valor;
  }
}

void Voz::silenciados(std::uint32_t id, std::vector<std::uint32_t> usuarios) {
  if (Persona* persona = buscar(id)) {
    persona->silenciados = std::move(usuarios);
  }
}

void Voz::susurros(std::uint32_t id, const Susurros& susurros) {
  if (Persona* persona = buscar(id)) {
    persona->susurros = susurros;
  }
}

void Voz::baja(std::uint32_t id) {
  const std::uint64_t numero = numero_de(id);
  personas_.erase(std::remove_if(personas_.begin(), personas_.end(),
                                 [id](const Persona& persona) { return persona.id == id; }),
                  personas_.end());
  pendientes_.erase(std::remove_if(pendientes_.begin(), pendientes_.end(),
                                   [numero](const Pendiente& pendiente) { return pendiente.numero == numero; }),
                    pendientes_.end());
  reindexar();
}

std::optional<std::uint32_t> Voz::recibir(const red::Direccion& origen,
                                          gsl::span<const std::uint8_t> datagrama, Instante ahora) {
  const auto separado = ok() ? protocolo::separar_numero(datagrama) : std::nullopt;
  Persona* persona = separado ? por_numero(separado->numero) : nullptr;
  if (persona == nullptr || separado->resto[0] == 0) {
    return std::nullopt;
  }
  const auto registro = separado->resto;
  const bool saludando = std::any_of(pendientes_.begin(), pendientes_.end(), [&](const Pendiente& pendiente) {
    return pendiente.numero == persona->numero && pendiente.origen == origen;
  });
  if (!persona->sesion || saludando || !solo_datos_cifrados(registro)) {
    return saludar(*persona, registro, origen, ahora);
  }
  if (persona->datagramas.tomar(ahora)) {
    atender(*persona, origen, registro, ahora);
  }
  return std::nullopt;
}

std::vector<std::uint32_t> Voz::revisar(Instante ahora) {
  for (auto& pendiente : pendientes_) {
    en_curso_ = por_numero(pendiente.numero);
    if (en_curso_ == nullptr || ahora >= pendiente.limite || pendiente.sesion->apreton() != cifrado::Paso::esperar_lectura) {
      pendiente.sesion.reset();
    }
    en_curso_ = nullptr;
  }
  pendientes_.erase(std::remove_if(pendientes_.begin(), pendientes_.end(),
                                   [](const Pendiente& pendiente) { return !pendiente.sesion; }),
                    pendientes_.end());
  std::vector<std::uint32_t> vencidas;
  for (auto& persona : personas_) {
    if (persona.sesion && ahora - persona.ultimo > opciones_.sin_datos) {
      persona.sesion.reset();
    }
    if (ahora >= persona.rotar_en) {
      persona.rotar_en = ahora + opciones_.rotacion;
      vencidas.push_back(persona.id);
    }
  }
  return vencidas;
}

bool Voz::tiene_voz(std::uint32_t id) const {
  return std::any_of(personas_.begin(), personas_.end(), [id](const Persona& persona) {
    return persona.id == id && persona.sesion;
  });
}

std::optional<protocolo::ClaveVoz> Voz::nueva_clave(Persona& persona, Instante ahora,
                                                    const Derivar& derivar) {
  if (cifrado::aleatorio(nullptr, persona.identidad.data(), persona.identidad.size()) != 0 ||
      !derivar(persona.identidad, persona.clave.bytes())) {
    return std::nullopt;
  }
  persona.rotar_en = proxima_rotacion(ahora);
  return protocolo::ClaveVoz{persona.identidad, fija_, persona.numero};
}

gsl::span<const std::uint8_t> Voz::elegir(cifrado::SesionTls& sesion,
                                          gsl::span<const std::uint8_t> identidad) {
  Persona* persona = en_curso_ != nullptr ? por_numero(en_curso_->numero) : nullptr;
  if (persona != nullptr && identidad.size() == persona->identidad.size() &&
      mbedtls_ct_memcmp(persona->identidad.data(), identidad.data(), identidad.size()) == 0) {
    sesion.marcar(persona->id);
    return persona->clave.bytes();
  }
  return {};
}

void Voz::atender(Persona& persona, const red::Direccion& origen, gsl::span<const std::uint8_t> registro, Instante ahora) {
  bool otro_origen = !(origen == persona.direccion);
  persona.sesion->entregar(registro);
  std::array<std::uint8_t, protocolo::kMaximoDatagrama> leido{};
  for (int vuelta = 0; vuelta < kLecturasPorDatagrama; ++vuelta) {
    std::size_t largo = 0;
    en_curso_ = &persona;
    const auto paso = persona.sesion->leer(leido, largo);
    en_curso_ = nullptr;
    if (paso != cifrado::Paso::listo) {
      if (paso != cifrado::Paso::esperar_lectura && !otro_origen) {
        persona.sesion.reset();
      }
      return;
    }
    if (otro_origen) {
      persona.direccion = origen;
      persona.sesion->cambiar_otro(origen);
      otro_origen = false;
    }
    persona.ultimo = ahora;
    const auto marco = protocolo::separar_datagrama(gsl::span<const std::uint8_t>(leido).first(largo));
    if (!marco) {
      continue;
    }
    if (marco->tipo == static_cast<std::uint16_t>(protocolo::TipoMensaje::medio_subida)) {
      auto subida = protocolo::leer_mensaje<protocolo::MedioSubida>(marco->cuerpo);
      if (subida && persona.paquetes.tomar(ahora)) {
        reenviar(persona, std::move(subida->medio));
      }
      return;
    } else if (marco->tipo == static_cast<std::uint16_t>(protocolo::TipoMensaje::ping)) {
      std::vector<std::uint8_t> respuesta;
      const auto ping = protocolo::leer_mensaje<protocolo::Ping>(marco->cuerpo);
      if (ping && protocolo::armar_datagrama(protocolo::Pong{ping->marca}, respuesta)) {
        en_curso_ = &persona;
        escribir(*persona.sesion, respuesta);
        en_curso_ = nullptr;
      }
    }
  }
}

void Voz::atender(Persona& persona, gsl::span<const std::uint8_t> datagrama, Instante ahora) {
  atender(persona, persona.direccion, datagrama, ahora);
}

void Voz::reenviar(const Persona& hablante, protocolo::Medio medio) {
  const auto le_llega = [&hablante, flujo = medio.flujo](const Persona& oyente) {
    if (flujo == 0) {
      return oyente.canal == hablante.canal;
    }
    const auto& destino = hablante.susurros[flujo - 1U];
    return (destino.canal != 0 && oyente.canal == destino.canal) ||
           std::binary_search(destino.personas.begin(), destino.personas.end(), oyente.id);
  };
  if ((hablante.silencio & protocolo::kSilencioMicrofono) != 0 || medio.flujo > hablante.susurros.size() ||
      !protocolo::armar_datagrama(protocolo::MedioBajada{hablante.id, std::move(medio)}, datagrama_)) {
    return;
  }
  for (auto& oyente : personas_) {
    if (oyente.id != hablante.id && le_llega(oyente) && oyente.sesion &&
        (oyente.silencio & protocolo::kSilencioAudio) == 0 &&
        !std::binary_search(oyente.silenciados.begin(), oyente.silenciados.end(), hablante.id)) {
      en_curso_ = &oyente;
      escribir(*oyente.sesion, datagrama_);
      en_curso_ = nullptr;
    }
  }
}

void Voz::escribir(cifrado::SesionTls& sesion, const std::vector<std::uint8_t>& datagrama) {
  std::size_t escritos = 0;
  sesion.escribir(datagrama, escritos);
}

std::optional<std::uint32_t> Voz::saludar(Persona& persona, gsl::span<const std::uint8_t> registro,
                                          const red::Direccion& origen, Instante ahora) {
  if (!persona.saludos.tomar(ahora)) {
    return std::nullopt;
  }
  const auto pendiente = std::find_if(pendientes_.begin(), pendientes_.end(), [&](const Pendiente& cual) {
    return cual.numero == persona.numero && cual.origen == origen;
  });
  if (pendiente != pendientes_.end()) {
    pendiente->sesion->entregar(registro);
    en_curso_ = &persona;
    const auto paso = pendiente->sesion->apreton();
    en_curso_ = nullptr;
    if (paso == cifrado::Paso::esperar_lectura) {
      return std::nullopt;
    }
    std::optional<std::uint32_t> atada;
    if (paso == cifrado::Paso::listo && pendiente->sesion->marca() == persona.id) {
      persona.sesion = std::move(pendiente->sesion);
      persona.direccion = origen;
      persona.paquetes = Cubeta(opciones_.rafaga_paquetes, opciones_.paquetes_por_segundo, ahora);
      persona.datagramas = Cubeta(opciones_.rafaga_datagramas, opciones_.datagramas_por_segundo, ahora);
      persona.ultimo = ahora;
      atada = persona.id;
    }
    pendientes_.erase(pendiente);
    return atada;
  }
  pendientes_.erase(std::remove_if(pendientes_.begin(), pendientes_.end(),
                                   [&](const Pendiente& cual) { return cual.numero == persona.numero; }),
                    pendientes_.end());
  if (pendientes_.size() >= opciones_.pendientes_en_total || !cubeta_escucha_.tomar(ahora)) {
    return std::nullopt;
  }
  if (!escucha_) {
    escucha_ = std::make_unique<cifrado::SesionTls>(*configs_[algoritmo_], con_numero_, origen);
  }
  if (!escucha_->reiniciar(origen, persona.numero)) {
    escucha_.reset();
    return std::nullopt;
  }
  const auto antes = escucha_->datagramas_enviados();
  escucha_->entregar(registro);
  en_curso_ = &persona;
  const auto paso = escucha_->apreton();
  en_curso_ = nullptr;
  if (paso == cifrado::Paso::esperar_lectura && escucha_->datagramas_enviados() > antes) {
    Pendiente nuevo(origen, std::move(escucha_), ahora + opciones_.plazo_saludo);
    nuevo.numero = persona.numero;
    pendientes_.push_back(std::move(nuevo));
  }
  return std::nullopt;
}

Voz::Persona* Voz::buscar(std::uint32_t id) {
  const auto encontrada = std::find_if(personas_.begin(), personas_.end(),
                                       [id](const Persona& persona) { return persona.id == id; });
  return encontrada == personas_.end() ? nullptr : &*encontrada;
}

}

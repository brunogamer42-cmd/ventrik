#include "client/guardados.h"

#include <algorithm>
#include <array>
#include <iterator>

#include <windows.h>

#include "common/archivos.h"
#include "common/protocol/bytes.h"
#include "common/texto.h"
#include "common/tipos_de_archivo.h"
#include "common/utf.h"

namespace ventrik::cliente {
namespace {
constexpr std::uint32_t kMarca = 0x52504B56;
constexpr std::uint16_t kVersion = 15;
constexpr std::uint16_t kVersionConLeidos = 2;
constexpr std::uint16_t kVersionConModo = 3;
constexpr std::uint16_t kVersionConSilencio = 4;
constexpr std::uint16_t kVersionConPersonas = 5;
constexpr std::uint16_t kVersionConAvisos = 6;
constexpr std::uint16_t kVersionConAjustes = 7;
constexpr std::uint16_t kVersionConAtras = 8;
constexpr std::uint16_t kVersionConOriginal = 9;
constexpr std::uint16_t kVersionConArchivos = 10;
constexpr std::uint16_t kVersionConBajadas = 11;
constexpr std::uint16_t kVersionConRed = 12;
constexpr std::uint16_t kVersionConNombreDelServidor = 13;
constexpr std::uint16_t kVersionConDirectorios = 14;
constexpr std::uint16_t kVersionConRespuesta = 15;
static_assert(protocolo::kMaximoDirectoriosAgregados == protocolo::kMaximoRelays);
constexpr std::size_t kTexto = 2 + kMaximoBytesNombre;
constexpr std::size_t kAjuste = 10;
constexpr std::size_t kHuella = std::tuple_size<cifrado::Huella::Bytes>::value;
constexpr std::size_t kDireccion = 1 + 16 + 2;
constexpr std::size_t kCamino = 1 + 2 + protocolo::kMaximoBytesNombreDeHost + 2;
constexpr std::size_t kRelay = 2 + protocolo::kMaximoBytesNombreRelay + kCamino + kHuella;
constexpr std::size_t kCaminos = 1 + protocolo::kMaximoCaminosDirectos * kCamino + 1 + kRelay;
constexpr std::size_t kAMedias =
    kDireccion + kHuella + 1 + 4 + 16 + 16 + 2 + protocolo::kMaximoBytesNombreArchivo + 8 + 32 + 2 + kMaximoBytesRuta;
constexpr std::size_t kBajada =
    kDireccion + kHuella + protocolo::kBytesIdArchivo + 8 + protocolo::kBytesHuellaArchivo + 2 + kMaximoBytesRuta;
static_assert(kMaximoArchivoGuardados >=
              13 + kTexto + kMaximoServidoresGuardados *
                                (kDireccion + kHuella + 3 * kTexto + 14 + kMaximoLeidosPorServidor * 8 +
                                 kMaximoPersonasPorServidor * (kTexto + 2) + kAjuste + 3 +
                                 protocolo::kMaximoCanales * (4 + kAjuste) + 1 + (kMaximoHuellasAtras + 1) * kHuella + 20 +
                                 kCaminos) +
                  2 + kMaximoAjustes * 4 + kMaximoBloqueDeAjustes + 1 +
                  (kMaximoSubidasAMedias + kMaximoBajadasAMedias) * kAMedias + 2 + kMaximoBajadasRecordadas * kBajada +
                  1 + protocolo::kMaximoRelays * kRelay + 1 + protocolo::kMaximoDirectoriosAgregados * kRelay);

struct MaximoDeAjuste {
  Ajuste ajuste;
  std::uint8_t maximo;
  std::size_t texto;
};

constexpr std::array<MaximoDeAjuste, 32> kMaximos = {
    {{Ajuste::ruido, static_cast<std::uint8_t>(Ruido::alta), 0},
     {Ajuste::eco, static_cast<std::uint8_t>(Eco::prendido), 0},
     {Ajuste::volumen_automatico, 1, 0},
     {Ajuste::bajar_otros, static_cast<std::uint8_t>(Bajar::mucho), 0},
     {Ajuste::al_cerrar, 1, 0},
     {Ajuste::al_minimizar, 1, 0},
     {Ajuste::entrar_al_ultimo, 1, 0},
     {Ajuste::al_entrar, 1, 0},
     {Ajuste::idioma, 0, 8},
     {Ajuste::teclas_sin_foco, 1, 0},
     {Ajuste::seguir_al_soltar, static_cast<std::uint8_t>(kSeguirAlSoltarMs.size() - 1), 0},
     {Ajuste::microfono, 0, kMaximoNombreDeDispositivo},
     {Ajuste::salida, 0, kMaximoNombreDeDispositivo},
     {Ajuste::volumen_avisos, kVolumenMaximo, 0},
     {Ajuste::avisos_de_texto, 1, 0},
     {Ajuste::avisos_de_voz, 1, 0},
     {Ajuste::avisos_de_conexion, 1, 0},
     {Ajuste::avisos_privados, 1, 0},
     {Ajuste::avisos_minimizada, 1, 0},
     {Ajuste::sonar_por, 0, kMaximoNombreDeDispositivo},
     {Ajuste::no_molestar, kNoMolestarSiempre, 0},
     {Ajuste::copia_de_identidad, 0, 80},
     {Ajuste::bloqueo, static_cast<std::uint8_t>(kMinutosDeBloqueo.size() - 1), 0},
     {Ajuste::maestra, 1, 0},
     {Ajuste::descargas_carpeta, 0, kMaximoBytesRuta},
     {Ajuste::descargas_tope, static_cast<std::uint8_t>(kTopesBajadaSola.size() - 1), 0},
     {Ajuste::descargas_velocidad, static_cast<std::uint8_t>(protocolo::kVelocidades.size() - 1), 0},
     {Ajuste::subidas_velocidad, static_cast<std::uint8_t>(protocolo::kVelocidades.size() - 1), 0},
     {Ajuste::usar_relay, 1, 0},
     {Ajuste::buscar_red_local_al_abrir, 1, 0},
     {Ajuste::directorio_oficial, 1, 0},
     {Ajuste::directorio_oficial_local, 1, 0}}};
constexpr std::array<std::size_t, 3> kSonidosApagados = {8, 9, 22};

bool es_valido(const MaximoDeAjuste& regla, const std::vector<std::uint8_t>& valor) {
  if (regla.texto == 0) {
    return valor.size() == 1 && valor[0] <= regla.maximo;
  }
  const std::string_view texto(reinterpret_cast<const char*>(valor.data()), valor.size());
  return !texto.empty() && texto.size() <= regla.texto && es_utf8_valido(texto);
}

std::uint16_t clave_de_susurro(std::size_t lugar) {
  return static_cast<std::uint16_t>(static_cast<std::size_t>(Ajuste::susurro_1) + lugar);
}

bool es_de_susurro(std::uint16_t clave) {
  return clave >= clave_de_susurro(0) && clave < clave_de_susurro(protocolo::kLugaresDeSusurro);
}

std::optional<Susurro> leer_susurro(gsl::span<const std::uint8_t> valor) {
  protocolo::Lector lector(valor);
  Susurro susurro;
  susurro.tecla = lector.leer_u8();
  susurro.canal = lector.leer_texto(kMaximoBytesNombre);
  const std::size_t cuantas = lector.leer_u8();
  for (std::size_t i = 0; i < cuantas && i < protocolo::kMaximoPersonasEnSusurro && lector.ok(); ++i) {
    susurro.personas.push_back(lector.leer_texto(kMaximoBytesNombre));
  }
  const bool bien = lector.terminado() && cuantas <= protocolo::kMaximoPersonasEnSusurro &&
                    es_tecla_valida(susurro.tecla) && (susurro.canal.empty() || es_nombre_valido(susurro.canal)) &&
                    std::all_of(susurro.personas.begin(), susurro.personas.end(),
                                [&susurro](const std::string& nombre) {
                                  return es_nombre_valido(nombre) &&
                                         std::count(susurro.personas.begin(), susurro.personas.end(), nombre) == 1;
                                });
  return bien ? std::optional<Susurro>(std::move(susurro)) : std::nullopt;
}

std::optional<MaximoDeAjuste> regla_de(std::uint16_t clave) {
  const auto conocido = std::find_if(kMaximos.begin(), kMaximos.end(), [clave](const MaximoDeAjuste& regla) {
    return static_cast<std::uint16_t>(regla.ajuste) == clave;
  });
  const auto entre = [clave](Ajuste primero) {
    return clave >= static_cast<std::size_t>(primero) && clave < static_cast<std::size_t>(primero) + kSonidos;
  };
  return conocido != kMaximos.end()   ? std::optional<MaximoDeAjuste>(*conocido)
         : entre(Ajuste::sonido_1) ? std::optional<MaximoDeAjuste>({Ajuste::sonido_1, 1, 0})
         : entre(Ajuste::propio_1) ? std::optional<MaximoDeAjuste>({Ajuste::propio_1, 0, kMaximoNombreDePropio})
                                   : std::nullopt;
}

bool son_validos(const std::map<std::uint16_t, std::vector<std::uint8_t>>& ajustes) {
  std::size_t total = 0;
  for (const auto& [clave, valor] : ajustes) {
    total += valor.size();
    const auto regla = regla_de(clave);
    if (valor.size() > kMaximoLargoDeAjuste || (regla && !es_valido(*regla, valor)) ||
        (es_de_susurro(clave) && !leer_susurro(valor))) {
      return false;
    }
  }
  return ajustes.size() <= kMaximoAjustes && total <= kMaximoBloqueDeAjustes;
}

bool nombre_opcional(const std::string& nombre) { return nombre.empty() || es_nombre_valido(nombre); }

bool leer_ajuste(protocolo::Lector& lector, AjusteDeAvisos& ajuste) {
  ajuste.silenciado_hasta = lector.leer_u64();
  const std::uint8_t aun = lector.leer_u8();
  const std::uint8_t avisar = lector.leer_u8();
  ajuste.aun_con_mencion = aun == 1;
  ajuste.avisar = static_cast<Avisar>(avisar);
  return aun <= 1 && avisar <= static_cast<std::uint8_t>(Avisar::nada);
}

void escribir_ajuste(protocolo::Escritor& escritor, const AjusteDeAvisos& ajuste) {
  escritor.escribir_u64(ajuste.silenciado_hasta);
  escritor.escribir_u8(ajuste.aun_con_mencion ? 1 : 0);
  escritor.escribir_u8(static_cast<std::uint8_t>(ajuste.avisar));
}

bool leer_avisos(protocolo::Lector& lector, AvisosDelServidor& avisos) {
  bool bien = leer_ajuste(lector, avisos.servidor);
  const std::uint8_t contar_todos = lector.leer_u8();
  const std::uint8_t sonidos = lector.leer_u8();
  avisos.contar_todos = contar_todos == 1;
  avisos.sonidos_de_voz = sonidos == 1;
  const std::size_t canales = lector.leer_u8();
  for (std::size_t i = 0; i < canales && lector.ok(); ++i) {
    AvisosDeCanal canal;
    canal.canal = lector.leer_u32();
    bien = leer_ajuste(lector, canal.ajuste) && bien;
    avisos.canales.push_back(canal);
  }
  return bien && contar_todos <= 1 && sonidos <= 1;
}

bool es_direccion_guardable(const red::Direccion& direccion) {
  return red::normalizada(direccion) == direccion && direccion.puerto != 0 && direccion.zona == 0 &&
         (direccion.familia == red::Familia::ipv4   ? direccion.ipv4 != 0
          : direccion.familia == red::Familia::ipv6 ? direccion.ipv6 != std::array<std::uint8_t, 16>{}
                                                    : false);
}

bool es_camino_guardable(const protocolo::Camino& camino) {
  if (camino.tipo == protocolo::TipoDeCamino::nombre) {
    return protocolo::es_nombre_de_host_valido(camino.nombre) && camino.direccion.puerto != 0;
  }
  if (camino.tipo == protocolo::TipoDeCamino::ipv4) {
    return camino.direccion.familia == red::Familia::ipv4 && es_direccion_guardable(camino.direccion) &&
           (camino.direccion.ipv4 >> 28) != 0xE && camino.direccion.ipv4 != 0xFFFFFFFF;
  }
  if (camino.tipo == protocolo::TipoDeCamino::ipv6) {
    return camino.direccion.familia == red::Familia::ipv6 && es_direccion_guardable(camino.direccion) &&
           camino.direccion.ipv6[0] != 0xFF;
  }
  return false;
}

bool mismo_camino(const protocolo::Camino& a, const protocolo::Camino& b) {
  return a.tipo == b.tipo && a.direccion == b.direccion && a.nombre == b.nombre;
}

bool es_relay_guardable(const protocolo::RelayConocido& relay) {
  return nombre_opcional(relay.nombre) && es_camino_guardable(relay.camino) &&
         relay.huella != cifrado::Huella::Bytes{};
}

bool son_validos(const protocolo::Caminos& caminos) {
  if (caminos.directos.size() > protocolo::kMaximoCaminosDirectos) {
    return false;
  }
  for (auto camino = caminos.directos.begin(); camino != caminos.directos.end(); ++camino) {
    if (!es_camino_guardable(*camino) ||
        std::any_of(caminos.directos.begin(), camino,
                    [&camino](const protocolo::Camino& otro) { return mismo_camino(otro, *camino); })) {
      return false;
    }
  }
  return !caminos.relay || es_relay_guardable(*caminos.relay);
}

void limpiar(protocolo::Caminos& caminos) {
  std::vector<protocolo::Camino> guardables;
  for (const protocolo::Camino& camino : caminos.directos) {
    if (guardables.size() >= protocolo::kMaximoCaminosDirectos) {
      break;
    }
    if (!es_camino_guardable(camino)) {
      continue;
    }
    const bool repetido = std::any_of(guardables.begin(), guardables.end(),
                                      [&camino](const protocolo::Camino& otro) { return mismo_camino(otro, camino); });
    if (!repetido) {
      guardables.push_back(camino);
    }
  }
  caminos.directos = std::move(guardables);
  if (caminos.relay && !es_relay_guardable(*caminos.relay)) {
    caminos.relay.reset();
  }
}

bool es_valida(const PersonaGuardada& persona) {
  return es_nombre_valido(persona.nombre) && persona.volumen <= kVolumenMaximo;
}

bool es_valido(const ServidorGuardado& servidor) {
  const auto& leidos = servidor.leidos;
  for (std::size_t i = 0; i < leidos.size(); ++i) {
    if (leidos[i].canal == 0 || (i > 0 && leidos[i - 1].canal >= leidos[i].canal)) {
      return false;
    }
  }
  const auto& personas = servidor.personas;
  for (auto persona = personas.begin(); persona != personas.end(); ++persona) {
    if (!es_valida(*persona) || std::any_of(personas.begin(), persona, [&persona](const PersonaGuardada& otra) {
          return otra.nombre == persona->nombre;
        })) {
      return false;
    }
  }
  return es_direccion_guardable(servidor.direccion) && es_nombre_valido(servidor.nombre) &&
         nombre_opcional(servidor.nombre_servidor) &&
         nombre_opcional(servidor.nombre_canal) && leidos.size() <= kMaximoLeidosPorServidor &&
         personas.size() <= kMaximoPersonasPorServidor && son_validos(servidor.avisos) &&
         servidor.atras.size() <= kMaximoHuellasAtras && servidor.bajado_solo_hoy <= kTopeBajadaSolaPorDia &&
         son_validos(servidor.caminos);
}

bool son_validas(const std::vector<TransferenciaGuardada>& a_medias) {
  const auto subidas = static_cast<std::size_t>(
      std::count_if(a_medias.begin(), a_medias.end(), [](const TransferenciaGuardada& una) { return una.subida; }));
  return std::all_of(a_medias.begin(), a_medias.end(),
                     [](const TransferenciaGuardada& una) { return es_valida(una); }) &&
         subidas <= kMaximoSubidasAMedias && a_medias.size() - subidas <= kMaximoBajadasAMedias;
}

bool son_validas(const std::vector<BajadaRecordada>& bajadas) {
  if (bajadas.size() > kMaximoBajadasRecordadas) {
    return false;
  }
  for (auto bajada = bajadas.begin(); bajada != bajadas.end(); ++bajada) {
    if (!es_valida(*bajada) || std::any_of(bajadas.begin(), bajada, [&bajada](const BajadaRecordada& otra) {
          return otra.servidor == bajada->servidor && otra.archivo == bajada->archivo;
        })) {
      return false;
    }
  }
  return true;
}

bool son_validos(const std::vector<protocolo::RelayConocido>& relays) {
  if (relays.size() > protocolo::kMaximoRelays) {
    return false;
  }
  for (auto relay = relays.begin(); relay != relays.end(); ++relay) {
    if (!es_relay_guardable(*relay) ||
        std::any_of(relays.begin(), relay,
                    [&relay](const protocolo::RelayConocido& otro) { return otro.huella == relay->huella; })) {
      return false;
    }
  }
  return true;
}

void leer_direccion_guardada(protocolo::Lector& lector, std::uint16_t version, red::Direccion& direccion) {
  if (version >= kVersionConRed) {
    protocolo::leer_direccion(lector, direccion);
    return;
  }
  direccion.ipv4 = lector.leer_u32();
  direccion.puerto = lector.leer_u16();
}

bool leer_a_medias(protocolo::Lector& lector, std::uint16_t version, std::vector<TransferenciaGuardada>& a_medias) {
  const std::size_t cuantas = lector.leer_u8();
  for (std::size_t i = 0; i < cuantas && lector.ok(); ++i) {
    TransferenciaGuardada una;
    leer_direccion_guardada(lector, version, una.servidor);
    const auto huella_servidor = lector.leer_bytes(una.huella_servidor.size());
    if (lector.ok()) {
      std::copy(huella_servidor.begin(), huella_servidor.end(), una.huella_servidor.begin());
    }
    una.subida = lector.leer_booleano();
    una.canal = lector.leer_u32();
    const auto archivo = lector.leer_bytes(una.archivo.size());
    if (lector.ok()) {
      std::copy(archivo.begin(), archivo.end(), una.archivo.begin());
    }
    const auto numero = lector.leer_bytes(una.numero.size());
    if (lector.ok()) {
      std::copy(numero.begin(), numero.end(), una.numero.begin());
    }
    una.nombre = lector.leer_texto(protocolo::kMaximoBytesNombreArchivo);
    una.tamano = lector.leer_u64();
    const auto huella = lector.leer_bytes(una.huella.size());
    if (lector.ok()) {
      std::copy(huella.begin(), huella.end(), una.huella.begin());
    }
    una.ruta = lector.leer_texto(kMaximoBytesRuta);
    a_medias.push_back(std::move(una));
  }
  return lector.ok();
}

void escribir_a_medias(protocolo::Escritor& escritor, const std::vector<TransferenciaGuardada>& a_medias) {
  escritor.escribir_u8(static_cast<std::uint8_t>(a_medias.size()));
  for (const TransferenciaGuardada& una : a_medias) {
    protocolo::escribir_direccion(escritor, una.servidor);
    escritor.escribir_bytes(una.huella_servidor);
    escritor.escribir_booleano(una.subida);
    escritor.escribir_u32(una.canal);
    escritor.escribir_bytes(una.archivo);
    escritor.escribir_bytes(una.numero);
    escritor.escribir_texto(una.nombre, protocolo::kMaximoBytesNombreArchivo);
    escritor.escribir_u64(una.tamano);
    escritor.escribir_bytes(una.huella);
    escritor.escribir_texto(una.ruta, kMaximoBytesRuta);
  }
}

bool leer_bajadas(protocolo::Lector& lector, std::uint16_t version, std::vector<BajadaRecordada>& bajadas) {
  const std::size_t cuantas = lector.leer_u16();
  if (cuantas > kMaximoBajadasRecordadas) {
    return false;
  }
  for (std::size_t i = 0; i < cuantas && lector.ok(); ++i) {
    BajadaRecordada una;
    leer_direccion_guardada(lector, version, una.servidor);
    const auto huella_servidor = lector.leer_bytes(una.huella_servidor.size());
    if (lector.ok()) {
      std::copy(huella_servidor.begin(), huella_servidor.end(), una.huella_servidor.begin());
    }
    const auto archivo = lector.leer_bytes(una.archivo.size());
    if (lector.ok()) {
      std::copy(archivo.begin(), archivo.end(), una.archivo.begin());
    }
    una.tamano = lector.leer_u64();
    const auto huella = lector.leer_bytes(una.huella.size());
    if (lector.ok()) {
      std::copy(huella.begin(), huella.end(), una.huella.begin());
    }
    una.ruta = lector.leer_texto(kMaximoBytesRuta);
    bajadas.push_back(std::move(una));
  }
  return lector.ok();
}

void escribir_bajadas(protocolo::Escritor& escritor, const std::vector<BajadaRecordada>& bajadas) {
  escritor.escribir_u16(static_cast<std::uint16_t>(bajadas.size()));
  for (const BajadaRecordada& una : bajadas) {
    protocolo::escribir_direccion(escritor, una.servidor);
    escritor.escribir_bytes(una.huella_servidor);
    escritor.escribir_bytes(una.archivo);
    escritor.escribir_u64(una.tamano);
    escritor.escribir_bytes(una.huella);
    escritor.escribir_texto(una.ruta, kMaximoBytesRuta);
  }
}

bool chocan(const ServidorGuardado& a, const ServidorGuardado& b) {
  return a.direccion == b.direccion && (!a.caminos.relay || !b.caminos.relay || conoce_huella(a, b.huella) ||
                                        conoce_huella(b, a.huella));
}

bool son_validos(const Guardados& guardados) {
  const auto& servidores = guardados.servidores;
  for (auto servidor = servidores.begin(); servidor != servidores.end(); ++servidor) {
    if (!es_valido(*servidor) ||
        std::any_of(servidores.begin(), servidor,
                    [&servidor](const ServidorGuardado& otro) { return chocan(otro, *servidor); })) {
      return false;
    }
  }
  return servidores.size() <= kMaximoServidoresGuardados && nombre_opcional(guardados.nombre) &&
         son_validos(guardados.ajustes) && son_validas(guardados.a_medias) && son_validas(guardados.bajadas) &&
         son_validos(guardados.relays) && son_validos(guardados.directorios) && es_tecla_valida(guardados.tecla_hablar) &&
         guardados.sensibilidad <= kSensibilidadMaxima && protocolo::es_silencio_valido(guardados.silencio) &&
         guardados.volumen_microfono <= kVolumenMaximo && guardados.volumen_salida <= kVolumenMaximo;
}

std::wstring ruta(const std::wstring& carpeta) {
  return carpeta.empty() ? carpeta : carpeta + L"\\programa.dat";
}

}

bool es_relay_valido(const protocolo::RelayConocido& relay) { return es_relay_guardable(relay); }

LecturaGuardados leer_guardados(gsl::span<const std::uint8_t> datos, Guardados& guardados) {
  protocolo::Lector lector(datos);
  if (lector.leer_u32() != kMarca) {
    return LecturaGuardados::danados;
  }
  const std::uint16_t version = lector.leer_u16();
  if (lector.ok() && version > kVersion) {
    return LecturaGuardados::version_nueva;
  }
  Guardados leidos;
  leidos.tecla_hablar = lector.leer_u8();
  if (version >= kVersionConModo) {
    const std::uint8_t modo = lector.leer_u8();
    leidos.por_voz = modo == 1;
    leidos.sensibilidad = lector.leer_u8();
    if (modo > 1) {
      return LecturaGuardados::danados;
    }
  }
  if (version >= kVersionConSilencio) {
    leidos.silencio = lector.leer_u8();
    leidos.volumen_microfono = lector.leer_u8();
    leidos.volumen_salida = lector.leer_u8();
  }
  leidos.nombre = lector.leer_texto(kMaximoBytesNombre);
  const std::size_t cantidad = lector.leer_u8();
  for (std::size_t i = 0; i < cantidad && lector.ok(); ++i) {
    ServidorGuardado servidor;
    leer_direccion_guardada(lector, version, servidor.direccion);
    const auto huella = lector.leer_bytes(servidor.huella.size());
    if (lector.ok()) {
      std::copy(huella.begin(), huella.end(), servidor.huella.begin());
    }
    servidor.nombre = lector.leer_texto(kMaximoBytesNombre);
    servidor.texto = lector.leer_u32();
    servidor.nombre_canal = lector.leer_texto(kMaximoBytesNombre);
    servidor.ultima_vez_ms = lector.leer_u64();
    const std::size_t cuantos = version >= kVersionConLeidos ? lector.leer_u8() : 0;
    for (std::size_t j = 0; j < cuantos && lector.ok(); ++j) {
      const std::uint32_t canal = lector.leer_u32();
      servidor.leidos.push_back({canal, lector.leer_u32()});
    }
    const std::size_t personas = version >= kVersionConPersonas ? lector.leer_u8() : 0;
    for (std::size_t j = 0; j < personas && lector.ok(); ++j) {
      PersonaGuardada persona;
      persona.nombre = lector.leer_texto(kMaximoBytesNombre);
      persona.volumen = lector.leer_u8();
      const std::uint8_t silenciada = lector.leer_u8();
      persona.silenciada = silenciada == 1;
      if (silenciada > 1) {
        return LecturaGuardados::danados;
      }
      servidor.personas.push_back(std::move(persona));
    }
    if (version >= kVersionConAvisos && !leer_avisos(lector, servidor.avisos)) {
      return LecturaGuardados::danados;
    }
    const std::size_t atras = version >= kVersionConAtras ? lector.leer_u8() : 0;
    for (std::size_t j = 0; j < atras && j <= kMaximoHuellasAtras && lector.ok(); ++j) {
      const auto vieja = lector.leer_bytes(kHuella);
      servidor.atras.emplace_back();
      std::copy(vieja.begin(), vieja.end(), servidor.atras.back().begin());
    }
    servidor.original = servidor.atras.empty() ? servidor.huella : servidor.atras.front();
    if (version >= kVersionConOriginal) {
      const auto original = lector.leer_bytes(kHuella);
      std::copy(original.begin(), original.end(), servidor.original.begin());
    }
    if (version >= kVersionConArchivos) {
      servidor.dia_de_bajadas = lector.leer_u32();
      servidor.bajado_solo_hoy = lector.leer_u64();
    }
    if (version >= kVersionConRed) {
      protocolo::leer_caminos(lector, servidor.caminos);
    }
    if (version >= kVersionConNombreDelServidor) {
      servidor.nombre_servidor = lector.leer_texto(kMaximoBytesNombre);
    }
    if (version >= kVersionConRespuesta) {
      servidor.respondio_ms = lector.leer_u64();
    }
    leidos.servidores.push_back(std::move(servidor));
  }
  const std::size_t ajustes = version >= kVersionConAjustes ? lector.leer_u16() : 0;
  if (ajustes > kMaximoAjustes) {
    return LecturaGuardados::danados;
  }
  for (std::size_t i = 0; i < ajustes && lector.ok(); ++i) {
    const std::uint16_t clave = lector.leer_u16();
    const auto valor = lector.leer_bytes(lector.leer_u16());
    if (lector.ok() && !leidos.ajustes.empty() && leidos.ajustes.rbegin()->first >= clave) {
      return LecturaGuardados::danados;
    }
    leidos.ajustes.emplace(clave, std::vector<std::uint8_t>(valor.begin(), valor.end()));
  }
  if (version >= kVersionConArchivos && !leer_a_medias(lector, version, leidos.a_medias)) {
    return LecturaGuardados::danados;
  }
  if (version >= kVersionConBajadas && !leer_bajadas(lector, version, leidos.bajadas)) {
    return LecturaGuardados::danados;
  }
  if (version >= kVersionConRed) {
    const std::size_t relays = lector.leer_u8();
    if (relays > protocolo::kMaximoRelays) {
      return LecturaGuardados::danados;
    }
    for (std::size_t i = 0; i < relays && lector.ok(); ++i) {
      protocolo::RelayConocido relay;
      protocolo::leer_relay(lector, relay);
      leidos.relays.push_back(std::move(relay));
    }
  }
  if (version >= kVersionConDirectorios) {
    const std::size_t directorios = lector.leer_u8();
    if (directorios > protocolo::kMaximoDirectoriosAgregados) {
      return LecturaGuardados::danados;
    }
    for (std::size_t i = 0; i < directorios && lector.ok(); ++i) {
      protocolo::RelayConocido directorio;
      protocolo::leer_relay(lector, directorio);
      leidos.directorios.push_back(std::move(directorio));
    }
  }
  if (version == 0 || !lector.terminado() || !son_validos(leidos)) {
    return LecturaGuardados::danados;
  }
  guardados = std::move(leidos);
  return LecturaGuardados::leidos;
}

std::vector<std::uint8_t> armar_guardados(const Guardados& guardados) {
  if (!son_validos(guardados)) {
    return {};
  }
  protocolo::Escritor escritor;
  escritor.escribir_u32(kMarca);
  escritor.escribir_u16(kVersion);
  escritor.escribir_u8(guardados.tecla_hablar);
  escritor.escribir_u8(guardados.por_voz ? 1 : 0);
  escritor.escribir_u8(guardados.sensibilidad);
  escritor.escribir_u8(guardados.silencio);
  escritor.escribir_u8(guardados.volumen_microfono);
  escritor.escribir_u8(guardados.volumen_salida);
  escritor.escribir_texto(guardados.nombre, kMaximoBytesNombre);
  escritor.escribir_u8(static_cast<std::uint8_t>(guardados.servidores.size()));
  for (const ServidorGuardado& servidor : guardados.servidores) {
    protocolo::escribir_direccion(escritor, servidor.direccion);
    escritor.escribir_bytes(servidor.huella);
    escritor.escribir_texto(servidor.nombre, kMaximoBytesNombre);
    escritor.escribir_u32(servidor.texto);
    escritor.escribir_texto(servidor.nombre_canal, kMaximoBytesNombre);
    escritor.escribir_u64(servidor.ultima_vez_ms);
    escritor.escribir_u8(static_cast<std::uint8_t>(servidor.leidos.size()));
    for (const Leido& leido : servidor.leidos) {
      escritor.escribir_u32(leido.canal);
      escritor.escribir_u32(leido.numero);
    }
    escritor.escribir_u8(static_cast<std::uint8_t>(servidor.personas.size()));
    for (const PersonaGuardada& persona : servidor.personas) {
      escritor.escribir_texto(persona.nombre, kMaximoBytesNombre);
      escritor.escribir_u8(persona.volumen);
      escritor.escribir_u8(persona.silenciada ? 1 : 0);
    }
    escribir_ajuste(escritor, servidor.avisos.servidor);
    escritor.escribir_u8(servidor.avisos.contar_todos ? 1 : 0);
    escritor.escribir_u8(servidor.avisos.sonidos_de_voz ? 1 : 0);
    escritor.escribir_u8(static_cast<std::uint8_t>(servidor.avisos.canales.size()));
    for (const AvisosDeCanal& canal : servidor.avisos.canales) {
      escritor.escribir_u32(canal.canal);
      escribir_ajuste(escritor, canal.ajuste);
    }
    escritor.escribir_u8(static_cast<std::uint8_t>(servidor.atras.size()));
    for (const auto& huella : servidor.atras) {
      escritor.escribir_bytes(huella);
    }
    escritor.escribir_bytes(servidor.original);
    escritor.escribir_u32(servidor.dia_de_bajadas);
    escritor.escribir_u64(servidor.bajado_solo_hoy);
    protocolo::escribir_caminos(escritor, servidor.caminos);
    escritor.escribir_texto(servidor.nombre_servidor, kMaximoBytesNombre);
    escritor.escribir_u64(servidor.respondio_ms);
  }
  escritor.escribir_u16(static_cast<std::uint16_t>(guardados.ajustes.size()));
  for (const auto& [clave, valor] : guardados.ajustes) {
    escritor.escribir_u16(clave);
    escritor.escribir_u16(static_cast<std::uint16_t>(valor.size()));
    escritor.escribir_bytes(valor);
  }
  escribir_a_medias(escritor, guardados.a_medias);
  escribir_bajadas(escritor, guardados.bajadas);
  escritor.escribir_u8(static_cast<std::uint8_t>(guardados.relays.size()));
  for (const protocolo::RelayConocido& relay : guardados.relays) {
    protocolo::escribir_relay(escritor, relay);
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(guardados.directorios.size()));
  for (const protocolo::RelayConocido& directorio : guardados.directorios) {
    protocolo::escribir_relay(escritor, directorio);
  }
  if (!escritor.ok()) {
    return {};
  }
  return std::move(escritor).soltar();
}

std::optional<std::uint8_t> ajuste_u8(const Guardados& guardados, Ajuste ajuste) {
  const auto valor = guardados.ajustes.find(static_cast<std::uint16_t>(ajuste));
  return valor != guardados.ajustes.end() && valor->second.size() == 1 ? std::optional<std::uint8_t>(valor->second[0])
                                                                       : std::nullopt;
}

std::uint8_t ajuste_o(const Guardados& guardados, Ajuste ajuste, std::uint8_t de_fabrica) {
  return ajuste_u8(guardados, ajuste).value_or(de_fabrica);
}

std::string ajuste_texto(const Guardados& guardados, Ajuste ajuste) {
  const auto valor = guardados.ajustes.find(static_cast<std::uint16_t>(ajuste));
  return valor != guardados.ajustes.end() ? std::string(valor->second.begin(), valor->second.end()) : std::string();
}

void poner_ajuste(Guardados& guardados, Ajuste ajuste, std::uint8_t valor) {
  guardados.ajustes[static_cast<std::uint16_t>(ajuste)] = {valor};
}

void poner_texto(Guardados& guardados, Ajuste ajuste, std::string_view texto) {
  if (texto.empty()) {
    guardados.ajustes.erase(static_cast<std::uint16_t>(ajuste));
  } else {
    guardados.ajustes[static_cast<std::uint16_t>(ajuste)] = std::vector<std::uint8_t>(texto.begin(), texto.end());
  }
}

protocolo::OpcionesDeInvitacion opciones_de_invitar(const Guardados& guardados) {
  protocolo::OpcionesDeInvitacion opciones;
  const std::uint8_t vence = ajuste_o(guardados, Ajuste::invitar_vence, opciones.vence);
  const std::uint8_t usos = ajuste_o(guardados, Ajuste::invitar_usos, opciones.usos);
  opciones.vence = static_cast<std::size_t>(vence) < protocolo::kVencimientosDeInvitacion.size() ? vence : opciones.vence;
  opciones.usos = static_cast<std::size_t>(usos) < protocolo::kUsosDeInvitacion.size() ? usos : opciones.usos;
  opciones.sin_contrasena = ajuste_o(guardados, Ajuste::invitar_sin_contrasena, 0) == 1;
  opciones.temporal = ajuste_o(guardados, Ajuste::invitar_temporal, 0) == 1;
  return opciones;
}

bool recordar_opciones_de_invitar(Guardados& guardados, const protocolo::OpcionesDeInvitacion& opciones) {
  const auto antes = opciones_de_invitar(guardados);
  if (!protocolo::es_opciones_de_invitacion_validas(opciones) ||
      (antes.vence == opciones.vence && antes.usos == opciones.usos && antes.sin_contrasena == opciones.sin_contrasena &&
       antes.temporal == opciones.temporal)) {
    return false;
  }
  poner_ajuste(guardados, Ajuste::invitar_vence, opciones.vence);
  poner_ajuste(guardados, Ajuste::invitar_usos, opciones.usos);
  poner_ajuste(guardados, Ajuste::invitar_sin_contrasena, opciones.sin_contrasena ? 1 : 0);
  poner_ajuste(guardados, Ajuste::invitar_temporal, opciones.temporal ? 1 : 0);
  return true;
}

Ajuste ajuste_de_sonido(std::size_t sonido) {
  return static_cast<Ajuste>(static_cast<std::size_t>(Ajuste::sonido_1) + sonido);
}

Ajuste ajuste_de_propio(std::size_t sonido) {
  return static_cast<Ajuste>(static_cast<std::size_t>(Ajuste::propio_1) + sonido);
}

bool sonido_prendido(const Guardados& guardados, std::size_t sonido) {
  const bool de_fabrica = std::find(kSonidosApagados.begin(), kSonidosApagados.end(), sonido) == kSonidosApagados.end();
  return ajuste_o(guardados, ajuste_de_sonido(sonido), de_fabrica ? 1 : 0) == 1;
}

std::optional<Susurro> susurro_de(const Guardados& guardados, std::size_t lugar) {
  const auto valor = guardados.ajustes.find(clave_de_susurro(lugar));
  return lugar < protocolo::kLugaresDeSusurro && valor != guardados.ajustes.end() ? leer_susurro(valor->second)
                                                                                  : std::nullopt;
}

void poner_susurro(Guardados& guardados, std::size_t lugar, const std::optional<Susurro>& susurro) {
  if (lugar >= protocolo::kLugaresDeSusurro) {
    return;
  }
  if (!susurro) {
    guardados.ajustes.erase(clave_de_susurro(lugar));
    return;
  }
  protocolo::Escritor escritor;
  escritor.escribir_u8(susurro->tecla);
  escritor.escribir_texto(susurro->canal, kMaximoBytesNombre);
  escritor.escribir_u8(static_cast<std::uint8_t>(std::min<std::size_t>(susurro->personas.size(), 0xFF)));
  for (const std::string& nombre : susurro->personas) {
    escritor.escribir_texto(nombre, kMaximoBytesNombre);
  }
  if (escritor.ok() && leer_susurro(escritor.datos())) {
    guardados.ajustes[clave_de_susurro(lugar)] = std::move(escritor).soltar();
  }
}

protocolo::DestinosDeSusurro destinos_de(const Susurro& susurro, std::size_t lugar, std::uint32_t yo,
                                         const std::vector<protocolo::CanalInfo>& canales,
                                         const std::map<std::uint32_t, protocolo::UsuarioInfo>& usuarios) {
  protocolo::DestinosDeSusurro destinos{static_cast<std::uint8_t>(lugar + 1), 0, {}};
  const auto canal = std::find_if(canales.begin(), canales.end(), [&susurro](const protocolo::CanalInfo& cual) {
    return cual.tipo == protocolo::TipoCanal::voz && !susurro.canal.empty() && cual.nombre == susurro.canal;
  });
  destinos.canal = canal == canales.end() ? 0 : canal->id;
  for (const auto& [id, usuario] : usuarios) {
    if (id != 0 && id != yo && destinos.personas.size() < protocolo::kMaximoPersonasEnSusurro &&
        std::find(susurro.personas.begin(), susurro.personas.end(), usuario.nombre) != susurro.personas.end()) {
      destinos.personas.push_back(id);
    }
  }
  return destinos;
}

AjustesDeLimpieza limpieza_de(const Guardados& guardados, bool un_nucleo) {
  const auto valor = [&guardados](Ajuste ajuste, std::uint8_t de_fabrica) {
    return ajuste_u8(guardados, ajuste).value_or(de_fabrica);
  };
  return {static_cast<Ruido>(valor(Ajuste::ruido, un_nucleo ? 0 : 2)),
          static_cast<Eco>(valor(Ajuste::eco, un_nucleo ? 0 : 1)), valor(Ajuste::volumen_automatico, 1) == 1,
          static_cast<Bajar>(valor(Ajuste::bajar_otros, 0))};
}

bool es_tecla_valida(std::uint8_t tecla) {
  return tecla == 0 || (tecla >= VK_MBUTTON && tecla != VK_ESCAPE && (tecla < VK_SHIFT || tecla > VK_MENU) &&
                        tecla != 0xFF);
}

std::uint8_t tecla_para_hablar(std::uint8_t guardada) {
  return guardada == 0 ? kTeclaHablarPorDefecto : guardada;
}

ServidorGuardado* buscar_guardado(Guardados& guardados, const red::Direccion& direccion) {
  const red::Direccion buscada = red::normalizada(direccion);
  const auto encontrado = std::find_if(
      guardados.servidores.begin(), guardados.servidores.end(),
      [&buscada](const ServidorGuardado& servidor) { return servidor.direccion == buscada; });
  return encontrado == guardados.servidores.end() ? nullptr : &*encontrado;
}

ServidorGuardado* buscar_guardado(Guardados& guardados, const red::Direccion& direccion,
                                  const cifrado::Huella::Bytes& huella) {
  const red::Direccion buscada = red::normalizada(direccion);
  const auto encontrado =
      std::find_if(guardados.servidores.begin(), guardados.servidores.end(),
                   [&buscada, &huella](const ServidorGuardado& servidor) {
                     return servidor.direccion == buscada && (!servidor.caminos.relay || conoce_huella(servidor, huella));
                   });
  return encontrado == guardados.servidores.end() ? nullptr : &*encontrado;
}

std::uint64_t ultima_respuesta(const ServidorGuardado& servidor) {
  return std::max(servidor.ultima_vez_ms, servidor.respondio_ms);
}

bool anotar_respuesta(Guardados& guardados, const cifrado::Huella::Bytes& huella, std::uint64_t ahora_ms) {
  bool vale_guardar = false;
  for (ServidorGuardado& servidor : guardados.servidores) {
    if (conoce_huella(servidor, huella) &&
        (servidor.respondio_ms > ahora_ms || ahora_ms - servidor.respondio_ms >= kGuardarRespuestaCada)) {
      servidor.respondio_ms = ahora_ms;
      vale_guardar = true;
    }
  }
  return vale_guardar;
}

bool recordar(Guardados& guardados, ServidorGuardado servidor, bool solo_por_relay) {
  if (solo_por_relay && (!servidor.caminos.relay || !es_relay_guardable(*servidor.caminos.relay))) {
    return false;
  }
  servidor.direccion = red::normalizada(servidor.direccion);
  limpiar(servidor.caminos);
  if (!nombre_opcional(servidor.nombre_servidor)) {
    servidor.nombre_servidor.clear();
  }
  if (!es_valido(servidor)) {
    return false;
  }
  auto& servidores = guardados.servidores;
  for (auto anterior = servidores.begin(); anterior != servidores.end();) {
    if (!chocan(*anterior, servidor)) {
      ++anterior;
      continue;
    }
    if (servidor.leidos.empty() && anterior->huella == servidor.huella) {
      servidor.leidos = std::move(anterior->leidos);
    }
    anterior = servidores.erase(anterior);
  }
  servidores.insert(servidores.begin(), std::move(servidor));
  if (servidores.size() > kMaximoServidoresGuardados) {
    const auto callado = std::min_element(servidores.rbegin(), std::prev(servidores.rend()),
                                          [](const ServidorGuardado& a, const ServidorGuardado& b) {
                                            return ultima_respuesta(a) < ultima_respuesta(b);
                                          });
    servidores.erase(std::next(callado).base());
  }
  return true;
}

bool recordar(Guardados& guardados, ServidorGuardado servidor) {
  return recordar(guardados, std::move(servidor), false);
}

void cambiar_huella(ServidorGuardado& servidor, const cifrado::CadenaSeguida& cambio) {
  servidor.huella = cambio.nueva.bytes();
  for (const cifrado::Huella& huella : cambio.atras) {
    servidor.atras.push_back(huella.bytes());
  }
  if (servidor.atras.size() > kMaximoHuellasAtras) {
    servidor.atras.erase(servidor.atras.begin(),
                         servidor.atras.end() - static_cast<std::ptrdiff_t>(kMaximoHuellasAtras));
  }
}

bool conoce_huella(const ServidorGuardado& servidor, const cifrado::Huella::Bytes& huella) {
  return servidor.huella == huella || std::find(servidor.atras.begin(), servidor.atras.end(), huella) != servidor.atras.end();
}

std::vector<cifrado::Huella> huellas_atras(const ServidorGuardado& servidor) {
  return std::vector<cifrado::Huella>(servidor.atras.begin(), servidor.atras.end());
}

void ajustar_persona(std::vector<PersonaGuardada>& personas, PersonaGuardada persona) {
  if (!es_valida(persona)) {
    return;
  }
  personas.erase(std::remove_if(personas.begin(), personas.end(),
                                [&persona](const PersonaGuardada& otra) { return otra.nombre == persona.nombre; }),
                 personas.end());
  if (persona.volumen != kVolumenPorDefecto || persona.silenciada) {
    personas.insert(personas.begin(), std::move(persona));
  }
  if (personas.size() > kMaximoPersonasPorServidor) {
    personas.resize(kMaximoPersonasPorServidor);
  }
}

AjustesDeVoz ajustes_de_voz(const std::vector<PersonaGuardada>& personas,
                            const std::map<std::uint32_t, protocolo::UsuarioInfo>& usuarios) {
  AjustesDeVoz ajustes;
  for (auto usuario = usuarios.begin();
       usuario != usuarios.end() && ajustes.volumenes.size() < kMaximoPersonasPorServidor; ++usuario) {
    const auto persona = std::find_if(personas.begin(), personas.end(), [&usuario](const PersonaGuardada& guardada) {
      return guardada.nombre == usuario->second.nombre;
    });
    if (persona != personas.end()) {
      ajustes.volumenes.emplace_back(usuario->first, persona->silenciada ? 0 : persona->volumen);
      if (persona->silenciada) {
        ajustes.silenciados.push_back(usuario->first);
      }
    }
  }
  return ajustes;
}

bool es_valida(const TransferenciaGuardada& transferencia) {
  return es_direccion_guardable(transferencia.servidor) &&
         tipos::es_nombre_de_archivo_valido(transferencia.nombre) &&
         protocolo::es_tamano_de_archivo_valido(transferencia.tamano) && !transferencia.ruta.empty() &&
         transferencia.ruta.size() <= kMaximoBytesRuta && es_utf8_valido(transferencia.ruta) &&
         transferencia.huella_servidor != cifrado::Huella::Bytes{} &&
         (!transferencia.subida || transferencia.canal != 0);
}

bool es_valida(const BajadaRecordada& bajada) {
  return es_direccion_guardable(bajada.servidor) &&
         bajada.huella_servidor != cifrado::Huella::Bytes{} && bajada.archivo != protocolo::IdArchivo{} &&
         bajada.huella != protocolo::HuellaArchivo{} && protocolo::es_tamano_de_archivo_valido(bajada.tamano) &&
         !bajada.ruta.empty() && bajada.ruta.size() <= kMaximoBytesRuta && es_utf8_valido(bajada.ruta);
}

std::vector<TransferenciaGuardada> a_medias_de(const Guardados& guardados, const ServidorGuardado& servidor) {
  std::vector<TransferenciaGuardada> resultado;
  for (const TransferenciaGuardada& una : guardados.a_medias) {
    if (una.servidor == servidor.direccion && conoce_huella(servidor, una.huella_servidor)) {
      resultado.push_back(una);
    }
  }
  return resultado;
}

void poner_a_medias(Guardados& guardados, const ServidorGuardado& servidor, std::vector<TransferenciaGuardada> nuevas) {
  auto& a_medias = guardados.a_medias;
  a_medias.erase(std::remove_if(a_medias.begin(), a_medias.end(),
                                [&servidor](const TransferenciaGuardada& una) { return una.servidor == servidor.direccion; }),
                 a_medias.end());
  std::size_t subidas = 0;
  std::size_t bajadas = 0;
  for (const TransferenciaGuardada& una : a_medias) {
    ++(una.subida ? subidas : bajadas);
  }
  for (TransferenciaGuardada& una : nuevas) {
    una.huella_servidor = servidor.huella;
    if (!es_valida(una) || !(una.servidor == servidor.direccion)) {
      continue;
    }
    std::size_t& cuantas = una.subida ? subidas : bajadas;
    if (cuantas >= (una.subida ? kMaximoSubidasAMedias : kMaximoBajadasAMedias)) {
      continue;
    }
    ++cuantas;
    a_medias.push_back(std::move(una));
  }
}

const BajadaRecordada* bajada_de(const Guardados& guardados, const ServidorGuardado& servidor,
                                 const protocolo::IdArchivo& archivo) {
  const auto encontrada =
      std::find_if(guardados.bajadas.begin(), guardados.bajadas.end(), [&servidor, &archivo](const BajadaRecordada& una) {
        return una.servidor == servidor.direccion && conoce_huella(servidor, una.huella_servidor) &&
               una.archivo == archivo;
      });
  return encontrada == guardados.bajadas.end() ? nullptr : &*encontrada;
}

bool recordar_bajada(Guardados& guardados, const ServidorGuardado& servidor, BajadaRecordada bajada) {
  bajada.servidor = servidor.direccion;
  bajada.huella_servidor = servidor.huella;
  if (!es_valida(bajada)) {
    return false;
  }
  auto& bajadas = guardados.bajadas;
  const auto anterior = std::find_if(bajadas.begin(), bajadas.end(), [&bajada](const BajadaRecordada& una) {
    return una.servidor == bajada.servidor && una.archivo == bajada.archivo;
  });
  if (anterior != bajadas.end()) {
    if (anterior->huella_servidor == bajada.huella_servidor && anterior->tamano == bajada.tamano &&
        anterior->huella == bajada.huella && anterior->ruta == bajada.ruta) {
      return false;
    }
    bajadas.erase(anterior);
  }
  bajadas.push_back(std::move(bajada));
  while (bajadas.size() > kMaximoBajadasRecordadas) {
    bajadas.erase(bajadas.begin());
  }
  return true;
}

bool olvidar_bajada(Guardados& guardados, const ServidorGuardado& servidor, const protocolo::IdArchivo& archivo) {
  auto& bajadas = guardados.bajadas;
  const auto desde = std::remove_if(bajadas.begin(), bajadas.end(), [&servidor, &archivo](const BajadaRecordada& una) {
    return una.servidor == servidor.direccion && una.archivo == archivo;
  });
  const bool borro = desde != bajadas.end();
  bajadas.erase(desde, bajadas.end());
  return borro;
}

std::uint64_t tope_de_bajada_sola(const Guardados& guardados) {
  const std::uint8_t indice = ajuste_o(guardados, Ajuste::descargas_tope, kTopeBajadaSolaDeFabrica);
  return kTopesBajadaSola[indice < kTopesBajadaSola.size() ? indice : kTopeBajadaSolaDeFabrica];
}

std::uint32_t velocidad_de(const Guardados& guardados, Ajuste ajuste) {
  const std::uint8_t indice = ajuste_o(guardados, ajuste, 0);
  return indice < protocolo::kVelocidades.size() ? protocolo::kVelocidades[indice] : 0;
}

LecturaGuardados cargar_guardados(Guardados& guardados, const std::wstring& carpeta) {
  const std::wstring archivo = ruta(carpeta);
  if (archivo.empty()) {
    return LecturaGuardados::error;
  }
  borrar_temporales_de(archivo);
  cifrado::Secreto contenido;
  switch (leer_archivo(archivo, kMaximoArchivoGuardados, contenido)) {
    case LecturaArchivo::leido:
      return leer_guardados(contenido.bytes(), guardados);
    case LecturaArchivo::no_existe:
      return LecturaGuardados::leidos;
    case LecturaArchivo::demasiado_grande:
    case LecturaArchivo::error:
      break;
  }
  return LecturaGuardados::error;
}

bool guardar_guardados(const Guardados& guardados, const std::wstring& carpeta) {
  Guardados en_disco;
  const LecturaGuardados lectura = cargar_guardados(en_disco, carpeta);
  const std::vector<std::uint8_t> datos = armar_guardados(guardados);
  return (lectura == LecturaGuardados::leidos || lectura == LecturaGuardados::danados) && !datos.empty() &&
         crear_carpetas(carpeta) && escribir_archivo_completo(ruta(carpeta), datos);
}

}

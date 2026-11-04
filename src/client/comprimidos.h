#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/antivirus/antivirus.h"
#include "common/antivirus/caja.h"
#include "common/cifrado/secreto.h"
#include "textos_generados.h"

namespace ventrik::cliente {
constexpr std::uint64_t kMaximoBytesComprimido = 4ull * 1024 * 1024 * 1024;
constexpr std::uint32_t kMaximoArchivosComprimido = 10000;
constexpr std::uint32_t kMaximoEntradasComprimido = 20000;
constexpr std::uint64_t kEspacioDeMasComprimido = 1024ull * 1024 * 1024;
constexpr std::size_t kMaximoSalidaDe7zip = 16 * 1024 * 1024;
constexpr std::size_t kMaximoLineaDe7zip = 4096;
constexpr std::size_t kMaximoBytesRutaComprimido = 1024;
constexpr std::size_t kMaximoProfundidadComprimido = 32;
constexpr std::size_t kMaximoBytesContrasenaComprimido = 1024;
constexpr wchar_t kCarpetaTemporalComprimidos[] = L"ventrik_protegido";

struct EntradaDeLista {
  std::string ruta;
  std::uint64_t tamano = 0;
  bool carpeta = false;
  bool cifrada = false;
};

struct ListaDe7zip {
  std::vector<EntradaDeLista> entradas;
  std::uint32_t archivos = 0;
  std::uint64_t bytes = 0;
  bool cifrado = false;
  bool enlaces = false;
};

std::optional<ListaDe7zip> leer_lista_de_7zip(std::string_view salida);

bool es_contrasena_valida(std::string_view contrasena);

enum class Etapa : std::uint8_t { bajando_base, abriendo, analizando };

enum class Motivo : std::uint8_t {
  listo,
  contrasena_equivocada,
  contrasena_invalida,
  virus,
  no_se_pudo,
  bomba,
  enlaces,
  sin_espacio,
  sin_memoria,
  un_nucleo_en_voz,
  sin_7zip,
  sin_antivirus,
  sin_base,
  sin_caja,
  cancelado
};

struct OpcionesDeComprimido {
  antivirus::Programas siete_zip;
  antivirus::Programas clamav;
  std::wstring carpeta_temporal;
  std::chrono::milliseconds tiempo_de_lista{120000};
  std::chrono::milliseconds tiempo_de_abrir{1800000};
  std::chrono::milliseconds cada_cuanto_mirar_el_disco{250};
  std::uint64_t techo_de_memoria = antivirus::kTechoDeMemoria;
  std::uint64_t maximo_bytes = kMaximoBytesComprimido;
  std::uint32_t maximo_archivos = kMaximoArchivosComprimido;
  std::uint64_t espacio_de_mas = kEspacioDeMasComprimido;
  std::function<std::uint64_t(const std::wstring&)> espacio_libre;
  std::function<bool()> conseguir_base;
};

struct Revisado {
  Motivo motivo = Motivo::no_se_pudo;
  antivirus::Manija trabado;
  std::uint64_t tamano = 0;
};

std::wstring carpeta_temporal_de_comprimidos();

void vaciar_temporales_de_comprimidos(const std::wstring& carpeta);

std::uint64_t espacio_libre_en(const std::wstring& carpeta);

bool pide_contrasena_segun_la_lista(const antivirus::ResultadoDeCaja& lista);

bool siete_zip_pide_contrasena(const std::wstring& comprimido, const OpcionesDeComprimido& opciones,
                               std::function<bool()> seguir = {});

Revisado revisar_comprimido(const std::wstring& comprimido, const cifrado::Secreto& contrasena,
                            antivirus::Antivirus& antivirus, const OpcionesDeComprimido& opciones,
                            const std::function<void(Etapa)>& avance, const std::atomic<bool>* cancelar = nullptr);

Clave clave_de_motivo(Motivo motivo);

}

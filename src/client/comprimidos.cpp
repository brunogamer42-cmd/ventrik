#include "client/comprimidos.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct IUnknown;

#include <windows.h>

#include "common/archivos.h"
#include "common/cifrado/inicio.h"
#include "common/utf.h"

namespace ventrik::cliente {
namespace {

std::wstring con_prefijo_largo(const std::wstring& ruta) {
  if (ruta.rfind(L"\\\\?\\", 0) == 0) {
    return ruta;
  }
  if (ruta.rfind(L"\\\\", 0) == 0) {
    return L"\\\\?\\UNC\\" + ruta.substr(2);
  }
  return L"\\\\?\\" + ruta;
}

void borrar_arbol(const std::wstring& carpeta, int profundidad) {
  WIN32_FIND_DATAW datos{};
  const HANDLE buscador = FindFirstFileW(con_prefijo_largo(carpeta + L"\\*").c_str(), &datos);
  if (buscador != INVALID_HANDLE_VALUE) {
    do {
      const std::wstring nombre = datos.cFileName;
      if (nombre == L"." || nombre == L"..") {
        continue;
      }
      const std::wstring completa = carpeta + L"\\" + nombre;
      const std::wstring larga = con_prefijo_largo(completa);
      const DWORD atributos = datos.dwFileAttributes;
      const bool es_carpeta = (atributos & FILE_ATTRIBUTE_DIRECTORY) != 0;
      if ((atributos & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        if (es_carpeta) {
          RemoveDirectoryW(larga.c_str());
        } else {
          DeleteFileW(larga.c_str());
        }
        continue;
      }
      if ((atributos & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0) {
        SetFileAttributesW(larga.c_str(), FILE_ATTRIBUTE_NORMAL);
      }
      if (es_carpeta && profundidad < 64) {
        borrar_arbol(completa, profundidad + 1);
      } else if (es_carpeta) {
        RemoveDirectoryW(larga.c_str());
      } else {
        DeleteFileW(larga.c_str());
      }
    } while (FindNextFileW(buscador, &datos) != 0);
    FindClose(buscador);
  }
  RemoveDirectoryW(con_prefijo_largo(carpeta).c_str());
}

bool estan_los_programas(const antivirus::Programas& programas) {
  if (programas.carpeta.empty() || programas.huellas.empty()) {
    return false;
  }
  return std::all_of(programas.huellas.begin(), programas.huellas.end(), [&programas](const antivirus::HuellaFija& huella) {
    const DWORD atributos = GetFileAttributesW(con_prefijo_largo(programas.carpeta + L"\\" + huella.nombre).c_str());
    return atributos != INVALID_FILE_ATTRIBUTES &&
           (atributos & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == 0;
  });
}

std::wstring nombre_al_azar() {
  std::array<unsigned char, 8> bytes{};
  if (cifrado::aleatorio(nullptr, bytes.data(), bytes.size()) != 0) {
    return std::wstring();
  }
  const wchar_t hex[] = L"0123456789abcdef";
  std::wstring resultado;
  resultado.reserve(16);
  for (const unsigned char byte : bytes) {
    resultado.push_back(hex[byte >> 4]);
    resultado.push_back(hex[byte & 0x0f]);
  }
  return resultado;
}

bool es_nombre_de_corrida(const std::wstring& nombre) {
  if (nombre.size() != 17 || nombre[0] != L'p') {
    return false;
  }
  return std::all_of(nombre.begin() + 1, nombre.end(),
                     [](wchar_t c) { return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f'); });
}

std::wstring para_comparar(std::wstring texto) {
  if (!texto.empty()) {
    LCMapStringW(LOCALE_INVARIANT, LCMAP_UPPERCASE, texto.data(), static_cast<int>(texto.size()), &texto[0],
                 static_cast<int>(texto.size()));
  }
  return texto;
}

enum class Revision { bien, enlaces, distinto };

using Esperados = std::vector<std::pair<std::wstring, std::uint64_t>>;

Revision recorrer(const std::wstring& subcarpeta, const std::wstring& relativa, const std::set<std::wstring>& carpetas,
                  const Esperados& esperados, std::set<std::wstring>& vistos, Esperados& archivos,
                  std::size_t profundidad, std::uint32_t& total) {
  if (profundidad > kMaximoProfundidadComprimido + 1) {
    return Revision::distinto;
  }
  WIN32_FIND_DATAW datos{};
  const HANDLE busqueda = FindFirstFileW(con_prefijo_largo(subcarpeta + L"\\*").c_str(), &datos);
  if (busqueda == INVALID_HANDLE_VALUE) {
    return Revision::distinto;
  }
  Revision resultado = Revision::bien;
  do {
    const std::wstring nombre = datos.cFileName;
    if (nombre == L"." || nombre == L"..") {
      continue;
    }
    if (++total > kMaximoEntradasComprimido) {
      resultado = Revision::distinto;
      break;
    }
    if ((datos.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
      resultado = Revision::enlaces;
      break;
    }
    const std::wstring ruta_relativa = relativa.empty() ? nombre : relativa + L'\\' + nombre;
    const std::wstring clave = para_comparar(ruta_relativa);
    const std::wstring completa = subcarpeta + L'\\' + nombre;
    if ((datos.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
      if (carpetas.count(clave) == 0) {
        resultado = Revision::distinto;
        break;
      }
      resultado = recorrer(completa, ruta_relativa, carpetas, esperados, vistos, archivos, profundidad + 1, total);
      if (resultado != Revision::bien) {
        break;
      }
      continue;
    }
    const HANDLE manija = CreateFileW(con_prefijo_largo(completa).c_str(), FILE_READ_ATTRIBUTES,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                      FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (manija == INVALID_HANDLE_VALUE) {
      resultado = Revision::distinto;
      break;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    const BOOL leida = GetFileInformationByHandle(manija, &info);
    CloseHandle(manija);
    if (leida == 0) {
      resultado = Revision::distinto;
      break;
    }
    if (info.nNumberOfLinks != 1) {
      resultado = Revision::enlaces;
      break;
    }
    const auto esperado = std::lower_bound(
        esperados.begin(), esperados.end(), clave,
        [](const std::pair<std::wstring, std::uint64_t>& par, const std::wstring& buscada) { return par.first < buscada; });
    const std::uint64_t tamano =
        (static_cast<std::uint64_t>(datos.nFileSizeHigh) << 32) | static_cast<std::uint64_t>(datos.nFileSizeLow);
    if (esperado == esperados.end() || esperado->first != clave || !vistos.insert(clave).second ||
        tamano != esperado->second) {
      resultado = Revision::distinto;
      break;
    }
    archivos.emplace_back(completa, tamano);
  } while (FindNextFileW(busqueda, &datos) != 0);
  FindClose(busqueda);
  return resultado;
}

Revision revisar_lo_abierto(const std::wstring& carpeta, const ListaDe7zip& lista, Esperados& archivos) {
  std::set<std::wstring> carpetas;
  Esperados esperados;
  for (const EntradaDeLista& entrada : lista.entradas) {
    const std::wstring ancha = a_utf16(entrada.ruta);
    if (ancha.empty()) {
      return Revision::distinto;
    }
    const std::wstring clave = para_comparar(ancha);
    for (std::size_t barra = clave.find(L'\\'); barra != std::wstring::npos; barra = clave.find(L'\\', barra + 1)) {
      carpetas.insert(clave.substr(0, barra));
    }
    if (entrada.carpeta) {
      carpetas.insert(clave);
    } else {
      esperados.emplace_back(clave, entrada.tamano);
    }
  }
  std::sort(esperados.begin(), esperados.end());
  std::set<std::wstring> vistos;
  std::uint32_t total = 0;
  const Revision resultado = recorrer(carpeta, L"", carpetas, esperados, vistos, archivos, 1, total);
  if (resultado != Revision::bien) {
    return resultado;
  }
  return vistos.size() == esperados.size() ? Revision::bien : Revision::distinto;
}

bool aplanar(const Esperados& archivos, const std::wstring& destino, std::vector<antivirus::ArchivoAAnalizar>& tanda) {
  if (CreateDirectoryW(con_prefijo_largo(destino).c_str(), nullptr) == 0 && GetLastError() != ERROR_ALREADY_EXISTS) {
    return false;
  }
  for (const auto& [origen, tamano] : archivos) {
    const std::wstring nombre = nombre_al_azar();
    if (nombre.empty()) {
      return false;
    }
    const std::wstring nueva = destino + L"\\" + nombre + L".bin";
    if (MoveFileExW(con_prefijo_largo(origen).c_str(), con_prefijo_largo(nueva).c_str(), 0) == 0) {
      return false;
    }
    tanda.push_back(antivirus::ArchivoAAnalizar{nueva, tamano});
  }
  return true;
}

std::size_t contar(std::string_view texto, std::string_view buscado) {
  std::size_t conteo = 0;
  for (std::size_t pos = texto.find(buscado); pos != std::string_view::npos;
       pos = texto.find(buscado, pos + buscado.size())) {
    ++conteo;
  }
  return conteo;
}

Motivo motivo_de_7zip(const antivirus::ResultadoDeCaja& r, bool corto_por_disco) {
  if (r.fin == antivirus::FinDeCaja::sin_caja) {
    return Motivo::sin_caja;
  }
  if (r.fin == antivirus::FinDeCaja::cancelado) {
    return corto_por_disco ? Motivo::bomba : Motivo::cancelado;
  }
  if (r.fin != antivirus::FinDeCaja::termino) {
    return Motivo::no_se_pudo;
  }
  if (r.errores.find("Wrong password") != std::string::npos) {
    return Motivo::contrasena_equivocada;
  }
  if (r.codigo != 0) {
    return Motivo::no_se_pudo;
  }
  if (r.salida.find("(Y)es") != std::string::npos || contar(r.salida, "Enter password") > 1) {
    return Motivo::no_se_pudo;
  }
  return Motivo::listo;
}

Motivo motivo_de_problema(antivirus::Problema p) {
  switch (p) {
    case antivirus::Problema::ninguno:
      return Motivo::listo;
    case antivirus::Problema::sin_memoria:
      return Motivo::sin_memoria;
    case antivirus::Problema::un_nucleo_en_voz:
      return Motivo::un_nucleo_en_voz;
    case antivirus::Problema::sin_caja:
      return Motivo::sin_caja;
    case antivirus::Problema::sin_base:
    case antivirus::Problema::base_vencida:
      return Motivo::sin_base;
    case antivirus::Problema::falta:
    case antivirus::Problema::huella_distinta:
    case antivirus::Problema::sobra_archivo:
      return Motivo::sin_antivirus;
    case antivirus::Problema::fallo:
      return Motivo::no_se_pudo;
  }
  return Motivo::no_se_pudo;
}

Motivo analizar_con_base(antivirus::Antivirus& antivirus, const std::vector<antivirus::ArchivoAAnalizar>& tanda,
                         const OpcionesDeComprimido& opciones, bool pidio_base, const std::function<void(Etapa)>& avance,
                         const std::function<bool()>& cancelado) {
  std::vector<antivirus::Resultado> resultados;
  antivirus::Problema problema = antivirus.analizar(tanda, resultados);
  if ((problema == antivirus::Problema::sin_base || problema == antivirus::Problema::base_vencida) && !pidio_base &&
      opciones.conseguir_base) {
    if (avance) {
      avance(Etapa::bajando_base);
    }
    if (!opciones.conseguir_base()) {
      return cancelado() ? Motivo::cancelado : Motivo::sin_base;
    }
    if (cancelado()) {
      return Motivo::cancelado;
    }
    problema = antivirus.analizar(tanda, resultados);
  }
  const Motivo motivo = motivo_de_problema(problema);
  if (motivo != Motivo::listo) {
    return cancelado() ? Motivo::cancelado : motivo;
  }
  if (resultados.size() != tanda.size()) {
    return Motivo::no_se_pudo;
  }
  if (std::any_of(resultados.begin(), resultados.end(),
                  [](const antivirus::Resultado& r) { return r.conclusion == antivirus::Conclusion::virus; })) {
    return Motivo::virus;
  }
  if (std::any_of(resultados.begin(), resultados.end(),
                  [](const antivirus::Resultado& r) { return r.conclusion != antivirus::Conclusion::limpio; })) {
    return Motivo::no_se_pudo;
  }
  return Motivo::listo;
}

}

std::wstring carpeta_temporal_de_comprimidos() {
  std::array<wchar_t, MAX_PATH + 1> buffer{};
  const DWORD largo = GetTempPathW(static_cast<DWORD>(buffer.size()), buffer.data());
  if (largo == 0 || largo > MAX_PATH) {
    return std::wstring();
  }
  std::wstring ruta(buffer.data(), largo);
  if (ruta.back() != L'\\') {
    ruta += L'\\';
  }
  return ruta + kCarpetaTemporalComprimidos;
}

void vaciar_temporales_de_comprimidos(const std::wstring& carpeta) {
  if (carpeta.empty()) {
    return;
  }
  WIN32_FIND_DATAW datos{};
  const HANDLE buscador = FindFirstFileW(con_prefijo_largo(carpeta + L"\\*").c_str(), &datos);
  if (buscador == INVALID_HANDLE_VALUE) {
    return;
  }
  do {
    const std::wstring nombre = datos.cFileName;
    if (!es_nombre_de_corrida(nombre) || (datos.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
      continue;
    }
    const std::wstring completa = carpeta + L"\\" + nombre;
    if ((datos.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
      RemoveDirectoryW(con_prefijo_largo(completa).c_str());
    } else {
      borrar_arbol(completa, 0);
    }
  } while (FindNextFileW(buscador, &datos) != 0);
  FindClose(buscador);
}

std::uint64_t espacio_libre_en(const std::wstring& carpeta) {
  ULARGE_INTEGER libre{};
  if (GetDiskFreeSpaceExW(carpeta.c_str(), &libre, nullptr, nullptr) == 0) {
    return 0;
  }
  return static_cast<std::uint64_t>(libre.QuadPart);
}

Clave clave_de_motivo(Motivo motivo) {
  switch (motivo) {
    case Motivo::listo:
      return Clave::protegido_listo;
    case Motivo::contrasena_equivocada:
      return Clave::protegido_contrasena_equivocada;
    case Motivo::contrasena_invalida:
      return Clave::protegido_contrasena_invalida;
    case Motivo::virus:
      return Clave::protegido_virus;
    case Motivo::no_se_pudo:
      return Clave::protegido_no_se_pudo;
    case Motivo::bomba:
      return Clave::protegido_bomba;
    case Motivo::enlaces:
      return Clave::protegido_enlaces;
    case Motivo::sin_espacio:
      return Clave::protegido_sin_espacio;
    case Motivo::sin_memoria:
      return Clave::protegido_sin_memoria;
    case Motivo::un_nucleo_en_voz:
      return Clave::protegido_un_nucleo;
    case Motivo::sin_7zip:
      return Clave::protegido_sin_7zip;
    case Motivo::sin_antivirus:
      return Clave::protegido_sin_antivirus;
    case Motivo::sin_base:
      return Clave::protegido_sin_base_error;
    case Motivo::sin_caja:
      return Clave::protegido_sin_caja;
    case Motivo::cancelado:
      return Clave::protegido_cancelado;
  }
  return Clave::protegido_no_se_pudo;
}

bool siete_zip_pide_contrasena(const std::wstring& comprimido, const OpcionesDeComprimido& opciones,
                               std::function<bool()> seguir) {
  if (!antivirus::se_puede_armar_la_caja()) {
    return false;
  }
  antivirus::Trabados siete;
  if (antivirus::trabar_programas(opciones.siete_zip, siete) != antivirus::Problema::ninguno) {
    return false;
  }
  const std::wstring base = opciones.carpeta_temporal.empty() ? carpeta_temporal_de_comprimidos() : opciones.carpeta_temporal;
  if (base.empty() || !crear_carpetas(base)) {
    return false;
  }
  const std::wstring azar = nombre_al_azar();
  if (azar.empty()) {
    return false;
  }
  const std::wstring corrida = base + L"\\p" + azar;
  if (CreateDirectoryW(con_prefijo_largo(corrida).c_str(), nullptr) == 0) {
    return false;
  }
  struct Limpieza {
    explicit Limpieza(std::wstring r) : ruta(std::move(r)) {}
    ~Limpieza() { borrar_arbol(ruta, 0); }
    Limpieza(const Limpieza&) = delete;
    Limpieza& operator=(const Limpieza&) = delete;
    std::wstring ruta;
  } limpieza(corrida);
  antivirus::PedidoDeCaja pedido;
  pedido.programa = opciones.siete_zip.carpeta + L"\\7z.exe";
  pedido.argumentos = {L"l", L"-slt", L"-bd", L"-sccUTF-8", L"--", comprimido};
  pedido.carpeta_de_trabajo = corrida;
  pedido.carpeta_escribible = corrida;
  pedido.techo_de_memoria = opciones.techo_de_memoria;
  pedido.tiempo_maximo = opciones.tiempo_de_lista;
  pedido.prioridad_baja = true;
  pedido.maximo_salida = kMaximoSalidaDe7zip;
  pedido.seguir = std::move(seguir);
  pedido.entrada = cifrado::Secreto(1);
  pedido.entrada.bytes()[0] = static_cast<std::uint8_t>('\n');
  return pide_contrasena_segun_la_lista(antivirus::correr_en_caja(pedido));
}

Revisado revisar_comprimido(const std::wstring& comprimido, const cifrado::Secreto& contrasena,
                            antivirus::Antivirus& antivirus, const OpcionesDeComprimido& opciones,
                            const std::function<void(Etapa)>& avance, const std::atomic<bool>* cancelar) {
  Revisado resultado;
  const auto con = [&resultado](Motivo motivo) {
    resultado.motivo = motivo;
    return std::move(resultado);
  };
  const std::string_view escrita = cifrado::texto_de(contrasena);
  if (!es_contrasena_valida(escrita)) {
    return con(Motivo::contrasena_invalida);
  }
  static std::mutex candado;
  const std::lock_guard<std::mutex> guardia(candado);
  if (!antivirus::se_puede_armar_la_caja()) {
    return con(Motivo::sin_caja);
  }
  antivirus::Trabados siete;
  if (antivirus::trabar_programas(opciones.siete_zip, siete) != antivirus::Problema::ninguno) {
    return con(Motivo::sin_7zip);
  }
  if (!opciones.clamav.carpeta.empty() && !estan_los_programas(opciones.clamav)) {
    return con(Motivo::sin_antivirus);
  }
  antivirus::Manija archivo(
      CreateFileW(comprimido.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
  LARGE_INTEGER largo{};
  if (!archivo || archivo.get() == INVALID_HANDLE_VALUE || GetFileSizeEx(archivo.get(), &largo) == 0 ||
      largo.QuadPart < 0) {
    return con(Motivo::no_se_pudo);
  }
  const auto cancelado = [cancelar]() { return cancelar != nullptr && cancelar->load(); };
  const auto avisar = [&avance](Etapa etapa) {
    if (avance) {
      avance(etapa);
    }
  };
  if (cancelado()) {
    return con(Motivo::cancelado);
  }
  const bool pidio_base = antivirus.fecha_de_la_base_ms() == 0;
  if (pidio_base) {
    avisar(Etapa::bajando_base);
    if (!opciones.conseguir_base || !opciones.conseguir_base()) {
      return con(cancelado() ? Motivo::cancelado : Motivo::sin_base);
    }
  }
  if (cancelado()) {
    return con(Motivo::cancelado);
  }
  const std::wstring base = opciones.carpeta_temporal.empty() ? carpeta_temporal_de_comprimidos() : opciones.carpeta_temporal;
  if (base.empty() || !crear_carpetas(base)) {
    return con(Motivo::no_se_pudo);
  }
  vaciar_temporales_de_comprimidos(base);
  const std::wstring azar = nombre_al_azar();
  if (azar.empty()) {
    return con(Motivo::no_se_pudo);
  }
  const std::wstring corrida = base + L"\\p" + azar;
  if (CreateDirectoryW(con_prefijo_largo(corrida).c_str(), nullptr) == 0) {
    return con(Motivo::no_se_pudo);
  }
  struct Limpieza {
    explicit Limpieza(std::wstring ruta) : ruta_(std::move(ruta)) {}
    ~Limpieza() { borrar_arbol(ruta_, 0); }
    Limpieza(const Limpieza&) = delete;
    Limpieza& operator=(const Limpieza&) = delete;
    std::wstring ruta_;
  };
  const Limpieza limpieza(corrida);
  const auto armar_pedido = [&](std::vector<std::wstring> argumentos, std::chrono::milliseconds tiempo) {
    antivirus::PedidoDeCaja pedido;
    pedido.programa = opciones.siete_zip.carpeta + L"\\7z.exe";
    pedido.argumentos = std::move(argumentos);
    pedido.carpeta_de_trabajo = corrida;
    pedido.carpeta_escribible = corrida;
    pedido.techo_de_memoria = opciones.techo_de_memoria;
    pedido.tiempo_maximo = tiempo;
    pedido.prioridad_baja = true;
    pedido.maximo_salida = kMaximoSalidaDe7zip;
    pedido.entrada = cifrado::Secreto(escrita.size() + 1);
    for (std::size_t i = 0; i < escrita.size(); ++i) {
      pedido.entrada.bytes()[i] = static_cast<std::uint8_t>(escrita[i]);
    }
    pedido.entrada.bytes()[escrita.size()] = static_cast<std::uint8_t>('\n');
    return pedido;
  };
  avisar(Etapa::abriendo);
  const antivirus::ResultadoDeCaja r_lista = antivirus::correr_en_caja(
      armar_pedido({L"l", L"-slt", L"-bd", L"-sccUTF-8", L"--", comprimido}, opciones.tiempo_de_lista), cancelar);
  const Motivo m_lista = motivo_de_7zip(r_lista, false);
  if (m_lista != Motivo::listo) {
    return con(m_lista);
  }
  const std::optional<ListaDe7zip> lista = leer_lista_de_7zip(r_lista.salida);
  if (!lista) {
    return con(Motivo::no_se_pudo);
  }
  if (lista->enlaces) {
    return con(Motivo::enlaces);
  }
  if (lista->archivos > opciones.maximo_archivos || lista->bytes > opciones.maximo_bytes) {
    return con(Motivo::bomba);
  }
  const auto medir = [&opciones](const std::wstring& ruta) {
    return opciones.espacio_libre ? opciones.espacio_libre(ruta) : espacio_libre_en(ruta);
  };
  const std::uint64_t libre_antes = medir(corrida);
  if (lista->bytes > UINT64_MAX - opciones.espacio_de_mas || libre_antes < lista->bytes + opciones.espacio_de_mas) {
    return con(Motivo::sin_espacio);
  }
  const std::wstring abierto = corrida + L"\\x";
  antivirus::PedidoDeCaja pedido_abrir =
      armar_pedido({L"x", L"-bd", L"-sccUTF-8", L"-snl-", L"-snh-", L"-sns-", L"-spd", L"-aos", L"-o" + abierto, L"--",
                    comprimido},
                   opciones.tiempo_de_abrir);
  constexpr std::uint64_t kMinimoLibre = 256ull * 1024 * 1024;
  const std::uint64_t tope =
      lista->bytes + 64ull * 1024 * 1024 + static_cast<std::uint64_t>(lista->entradas.size()) * 8192ull;
  bool corto_por_disco = false;
  DWORD ultima = GetTickCount();
  pedido_abrir.seguir = [&]() -> bool {
    const DWORD ahora = GetTickCount();
    if (static_cast<std::uint64_t>(ahora - ultima) <
        static_cast<std::uint64_t>(opciones.cada_cuanto_mirar_el_disco.count())) {
      return true;
    }
    ultima = ahora;
    const std::uint64_t libre = medir(corrida);
    if (libre < kMinimoLibre || (libre_antes > libre && libre_antes - libre > tope)) {
      corto_por_disco = true;
      return false;
    }
    return true;
  };
  const antivirus::ResultadoDeCaja r_abrir = antivirus::correr_en_caja(pedido_abrir, cancelar);
  const Motivo m_abrir = motivo_de_7zip(r_abrir, corto_por_disco);
  if (m_abrir != Motivo::listo) {
    return con(m_abrir);
  }
  Esperados archivos;
  const Revision revision = revisar_lo_abierto(abierto, *lista, archivos);
  if (revision == Revision::enlaces) {
    return con(Motivo::enlaces);
  }
  if (revision == Revision::distinto) {
    return con(Motivo::no_se_pudo);
  }
  std::vector<antivirus::ArchivoAAnalizar> tanda;
  if (!aplanar(archivos, corrida + L"\\c", tanda)) {
    return con(Motivo::no_se_pudo);
  }
  if (cancelado()) {
    return con(Motivo::cancelado);
  }
  avisar(Etapa::analizando);
  const Motivo m_analisis = analizar_con_base(antivirus, tanda, opciones, pidio_base, avance, cancelado);
  if (m_analisis != Motivo::listo) {
    return con(m_analisis);
  }
  resultado.tamano = static_cast<std::uint64_t>(largo.QuadPart);
  resultado.trabado = std::move(archivo);
  return con(Motivo::listo);
}

}

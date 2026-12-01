#include "server/crear.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include <windows.h>

#include <aclapi.h>

#include <gsl/gsl>
#include <mbedtls/platform_util.h>
#include "common/cifrado/secreto.h"

#include "common/archivos.h"
#include "common/carpeta_de_archivos.h"
#include "common/cifrado/boveda.h"
#include "common/cifrado/identidad.h"
#include "common/utf.h"
#include "server/almacen.h"
#include "server/consulta.h"
#include "server/contrasena.h"
#include "server/invitaciones.h"
#include "server/mudanza.h"
#include "server/respaldo.h"
#include "server/servidor.h"

namespace ventrik::servidor {
namespace {

bool solo_para_el_dueno(const std::wstring& carpeta) {
  const HANDLE manija = CreateFileW(carpeta.c_str(), READ_CONTROL | WRITE_DAC,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (manija == INVALID_HANDLE_VALUE) {
    return false;
  }
  const auto cerrar = gsl::finally([manija] { CloseHandle(manija); });
  HANDLE token = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
    return false;
  }
  const auto cerrar_token = gsl::finally([token] { CloseHandle(token); });
  DWORD largo = 0;
  if (!GetTokenInformation(token, TokenUser, nullptr, 0, &largo) && GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
    return false;
  }
  std::vector<std::uint8_t> datos(largo);
  if (!GetTokenInformation(token, TokenUser, datos.data(), largo, &largo)) {
    return false;
  }
  const auto* usuario = reinterpret_cast<const TOKEN_USER*>(datos.data());
  std::array<std::uint8_t, SECURITY_MAX_SID_SIZE> sistema{};
  DWORD largo_sistema = static_cast<DWORD>(sistema.size());
  if (!CreateWellKnownSid(WinLocalSystemSid, nullptr, sistema.data(), &largo_sistema)) {
    return false;
  }
  std::array<EXPLICIT_ACCESSW, 2> permisos{};
  for (EXPLICIT_ACCESSW& permiso : permisos) {
    permiso.grfAccessPermissions = GENERIC_ALL;
    permiso.grfAccessMode = SET_ACCESS;
    permiso.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
    permiso.Trustee.TrusteeForm = TRUSTEE_IS_SID;
  }
  permisos[0].Trustee.TrusteeType = TRUSTEE_IS_USER;
  permisos[0].Trustee.ptstrName = static_cast<LPWSTR>(usuario->User.Sid);
  permisos[1].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
  permisos[1].Trustee.ptstrName = reinterpret_cast<LPWSTR>(sistema.data());
  PACL lista = nullptr;
  if (SetEntriesInAclW(static_cast<ULONG>(permisos.size()), permisos.data(), nullptr, &lista) != ERROR_SUCCESS) {
    return false;
  }
  const auto soltar = gsl::finally([lista] { LocalFree(lista); });
  return SetSecurityInfo(manija, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                         nullptr, nullptr, lista, nullptr) == ERROR_SUCCESS;
}

bool preparar_carpeta_de_archivos(const std::wstring& subcarpeta) {
  if (CreateDirectoryW(subcarpeta.c_str(), nullptr) == 0) {
    return false;
  }
  if (es_ntfs(subcarpeta) && !solo_para_el_dueno(subcarpeta)) {
    RemoveDirectoryW(subcarpeta.c_str());
    return false;
  }
  static constexpr char kMarca[] = "ventrik archivos v1";
  const auto bytes = gsl::make_span(reinterpret_cast<const std::uint8_t*>(kMarca), sizeof(kMarca) - 1);
  const std::wstring marca = subcarpeta + kArchivoMarcaCarpeta;
  if (escribir_archivo_nuevo(marca, bytes) != EscrituraNueva::escrito) {
    DeleteFileW(marca.c_str());
    RemoveDirectoryW(subcarpeta.c_str());
    return false;
  }
  return true;
}

bool guardar_archivos(Base& base, const protocolo::ConfigDeArchivos& config, const std::string& carpeta) {
  return base.guardar_config_de_archivos(config) && base.cambiar_retencion(static_cast<Retencion>(config.retencion)) &&
         (carpeta.empty() || base.guardar_texto("carpeta_archivos", carpeta));
}

bool codigo_valido(const protocolo::CodigoCorto& codigo) {
  std::string texto = protocolo::codigo_a_texto(codigo);
  const bool valido = !texto.empty();
  mbedtls_platform_zeroize(texto.data(), texto.size());
  return valido;
}

bool guardar_invitacion(Base& base, const cifrado::Boveda& boveda, const protocolo::ServidorNuevo& nuevo,
                        const cifrado::Huella::Bytes& huella_servidor) {
  const auto clave = boveda.derivar(cifrado::kEtiquetaInvitaciones);
  const std::uint64_t ahora = ahora_ms();
  auto invitacion =
      clave ? invitacion_nueva(*clave, nuevo.invitacion->secreto, nuevo.invitacion->codigo, nuevo.invitacion->opciones,
                               nuevo.dueno, ahora)
            : std::nullopt;
  if (invitacion) {
    sumar_huella_lenta(*invitacion, nuevo.invitacion->codigo, nuevo.red, huella_servidor);
  }
  const bool guardada = invitacion && base.crear_invitacion(*invitacion, ahora);
  if (invitacion && invitacion->huella_lenta) {
    cifrado::borrar(*invitacion->huella_lenta);
  }
  return guardada;
}

bool vacia(const std::wstring& carpeta) {
  WIN32_FIND_DATAW encontrado = {};
  const HANDLE busqueda = FindFirstFileW((carpeta + L"\\*").c_str(), &encontrado);
  if (busqueda == INVALID_HANDLE_VALUE) {
    return GetLastError() == ERROR_FILE_NOT_FOUND;
  }
  bool sin_nada = true;
  do {
    const std::wstring_view nombre = encontrado.cFileName;
    sin_nada = sin_nada && (nombre == L"." || nombre == L"..");
  } while (sin_nada && FindNextFileW(busqueda, &encontrado) != 0);
  FindClose(busqueda);
  return sin_nada;
}

}

bool guardar_seguridad(Base& base, const Seguridad& seguridad) {
  return base.guardar_seguridad(seguridad) && aplicar_en_la_base(base, seguridad);
}

Creado crear_servidor(const std::wstring& carpeta, const protocolo::ServidorNuevo& nuevo,
                      const std::string& nombre_general) {
  const bool existia = GetFileAttributesW(carpeta.c_str()) != INVALID_FILE_ATTRIBUTES;
  if (existia && !vacia(carpeta)) {
    return Creado::carpeta_ocupada;
  }
  if (!es_valida(nuevo.seguridad) || !cifrado::huella_de_publica(nuevo.dueno) ||
      !protocolo::es_valida(nuevo.archivos) || !protocolo::es_carpeta_de_archivos_valida(nuevo.carpeta_archivos) ||
      !protocolo::es_config_de_red_valida(nuevo.red) ||
      !protocolo::es_config_de_lista_valida(nuevo.lista) ||
      (nuevo.invitacion && (!protocolo::es_opciones_de_invitacion_validas(nuevo.invitacion->opciones) ||
                            !codigo_valido(nuevo.invitacion->codigo)))) {
    return Creado::datos_rotos;
  }
  const bool elegida = !nuevo.carpeta_archivos.empty();
  const RevisionDeCarpeta revision = elegida ? revisar_carpeta(a_utf16(nuevo.carpeta_archivos)) : RevisionDeCarpeta{};
  if (elegida && !sirve(revision)) {
    return revision.ocupada ? Creado::carpeta_ocupada : Creado::datos_rotos;
  }
  const std::wstring subcarpeta = (elegida ? revision.ruta : carpeta) + kSubcarpetaArchivos;
  const auto boveda = cifrado::Boveda::crear_nueva();
  const auto identidad = cifrado::IdentidadServidor::crear_nueva();
  const std::string_view arranque = cifrado::texto_de(nuevo.arranque);
  const auto archivo_boveda =
      boveda ? boveda->armar_archivo(arranque.empty() ? std::nullopt : std::optional<std::string_view>(arranque))
             : std::nullopt;
  const auto archivo_clave = boveda && identidad ? cifrado::cerrar_clave(*identidad, *boveda) : std::nullopt;
  auto clave_historial = boveda ? boveda->derivar(cifrado::kEtiquetaHistorial) : std::nullopt;
  const std::string_view contrasena = cifrado::texto_de(nuevo.contrasena);
  const auto hash = contrasena.empty() ? std::optional<std::string>(std::string()) : guardar_contrasena(contrasena);
  if (!archivo_boveda || !archivo_clave || !clave_historial || !hash) {
    return Creado::error_cifrado;
  }
  if (!crear_carpetas(carpeta)) {
    return Creado::error_escritura;
  }
  const std::wstring archivo_base = carpeta + kArchivoBase;
  bool base_creada = false;
  bool subcarpeta_creada = false;
  std::vector<std::wstring> escritos;
  const auto deshacer = gsl::finally([&] {
    for (const std::wstring& escrito : escritos) {
      borrar_con_ceros(escrito);
    }
    if (base_creada) {
      borrar_base(archivo_base);
    }
    if (subcarpeta_creada) {
      DeleteFileW((subcarpeta + kArchivoMarcaCarpeta).c_str());
      RemoveDirectoryW(subcarpeta.c_str());
    }
    if (!existia && (base_creada || subcarpeta_creada || !escritos.empty())) {
      RemoveDirectoryW(carpeta.c_str());
    }
  });
  if (GetFileAttributesW(archivo_base.c_str()) != INVALID_FILE_ATTRIBUTES) {
    return Creado::carpeta_ocupada;
  }
  base_creada = true;
  {
    const auto base = Base::abrir(archivo_base, nombre_general, std::move(*clave_historial));
    if (!base || !base->guardar_texto("nombre", nuevo.nombre) || !base->guardar_texto("contrasena", *hash) ||
        !guardar_archivos(*base, nuevo.archivos, elegida ? a_utf8(revision.ruta) : std::string()) ||
        !guardar_seguridad(*base, nuevo.seguridad) ||
        !base->guardar_usuario({nuevo.dueno, nuevo.nombre_dueno, true, false, 0, 0, 0}) ||
        !base->guardar_config_de_red(nuevo.red) ||
        !base->guardar_config_de_lista(nuevo.lista) ||
        (nuevo.invitacion && !guardar_invitacion(*base, *boveda, nuevo, identidad->huella().bytes()))) {
      return Creado::error_base;
    }
  }
  if (!preparar_carpeta_de_archivos(subcarpeta)) {
    return Creado::error_escritura;
  }
  subcarpeta_creada = true;
  for (const auto& [sufijo, contenido] :
       {std::make_pair(cifrado::kArchivoClave, &*archivo_clave), std::make_pair(cifrado::kArchivoBoveda, &*archivo_boveda)}) {
    const EscrituraNueva escrita = escribir_archivo_nuevo(carpeta + sufijo, *contenido);
    if (escrita != EscrituraNueva::escrito) {
      return escrita == EscrituraNueva::ya_existe ? Creado::carpeta_ocupada : Creado::error_escritura;
    }
    escritos.push_back(carpeta + sufijo);
  }
  escritos.clear();
  base_creada = false;
  subcarpeta_creada = false;
  return Creado::hecho;
}

}

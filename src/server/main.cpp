#include <algorithm>
#include <array>
#include <atomic>
#include <climits>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include <windows.h>

#include "common/archivos.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/cifrado/identidad.h"
#include "common/cifrado/inicio.h"
#include "common/cifrado/totp.h"
#include "common/proceso.h"
#include "common/protocol/hostear.h"
#include "common/red/red.h"
#include "common/sin_administrador.h"
#include "common/texto.h"
#include "common/textos.h"
#include "common/utf.h"
#include "common/version.h"
#include "server/crear.h"
#include "server/firewall.h"
#include "server/mudanza.h"
#include "server/prueba_de_puerto.h"
#include "server/registro.h"
#include "server/servidor.h"
#include "server/upnp.h"

namespace {

using ventrik::protocolo::SalidaServidor;
using Manija = std::unique_ptr<void, decltype(&CloseHandle)>;

constexpr LONGLONG kMaximoRegistro = 1024 * 1024;

std::atomic<bool> seguir_corriendo{true};
std::mutex candado_del_registro;
std::wstring ruta_del_registro;
HANDLE archivo_de_registro = INVALID_HANDLE_VALUE;
LONGLONG tamano_del_registro = 0;

BOOL WINAPI al_cortar(DWORD) {
  seguir_corriendo = false;
  return TRUE;
}

VOID CALLBACK al_detener(PVOID, BOOLEAN) { seguir_corriendo = false; }

int salir(SalidaServidor salida) { return static_cast<int>(salida); }

std::string con_ceros(WORD numero) { return (numero < 10 ? "0" : "") + std::to_string(numero); }

void abrir_registro(bool rotar) {
  if (archivo_de_registro != INVALID_HANDLE_VALUE) {
    CloseHandle(archivo_de_registro);
  }
  WIN32_FILE_ATTRIBUTE_DATA datos = {};
  tamano_del_registro = GetFileAttributesExW(ruta_del_registro.c_str(), GetFileExInfoStandard, &datos) != 0
                            ? static_cast<LONGLONG>(datos.nFileSizeHigh) << 32 | datos.nFileSizeLow
                            : 0;
  if (rotar || tamano_del_registro > kMaximoRegistro) {
    MoveFileExW(ruta_del_registro.c_str(), (ruta_del_registro + L".anterior").c_str(), MOVEFILE_REPLACE_EXISTING);
    tamano_del_registro = 0;
  }
  archivo_de_registro = CreateFileW(ruta_del_registro.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                                    OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

void escribir_linea(std::string_view texto) {
  const HANDLE salida = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD modo = 0;
  DWORD escritos = 0;
  if (!ruta_del_registro.empty()) {
    SYSTEMTIME hora = {};
    GetLocalTime(&hora);
    const std::string linea = std::to_string(hora.wYear) + "-" + con_ceros(hora.wMonth) + "-" + con_ceros(hora.wDay) +
                              " " + con_ceros(hora.wHour) + ":" + con_ceros(hora.wMinute) + ":" +
                              con_ceros(hora.wSecond) + " " + std::string(texto) + "\r\n";
    const std::lock_guard<std::mutex> cerrado(candado_del_registro);
    if (tamano_del_registro + static_cast<LONGLONG>(linea.size()) > kMaximoRegistro) {
      abrir_registro(true);
    }
    WriteFile(archivo_de_registro, linea.data(), static_cast<DWORD>(linea.size()), &escritos, nullptr);
    tamano_del_registro += escritos;
  } else if (GetConsoleMode(salida, &modo) != 0) {
    const std::wstring ancho = ventrik::a_utf16(texto) + L"\r\n";
    WriteConsoleW(salida, ancho.data(), static_cast<DWORD>(ancho.size()), &escritos, nullptr);
  } else {
    const std::string linea = std::string(texto) + "\r\n";
    WriteFile(salida, linea.data(), static_cast<DWORD>(linea.size()), &escritos, nullptr);
  }
}

ventrik::Clave clave_de(ventrik::servidor::Evento evento) {
  using ventrik::Clave;
  using ventrik::servidor::Evento;
  switch (evento) {
    case Evento::conectada: return Clave::servidor_conectada;
    case Evento::desconectada: return Clave::servidor_desconectada;
    case Evento::rechazo_cifrado: return Clave::servidor_rechazo_cifrado;
    case Evento::rechazo_saludo: return Clave::servidor_rechazo_saludo;
    case Evento::tiempo_vencido: return Clave::servidor_tiempo_vencido;
    case Evento::demasiadas_pendientes: return Clave::servidor_demasiadas_pendientes;
    case Evento::demasiadas_por_ip: return Clave::servidor_demasiadas_por_ip;
    case Evento::lleno: return Clave::servidor_lleno;
    case Evento::demasiado_rapido: return Clave::servidor_demasiado_rapido;
    case Evento::bloqueada: return Clave::servidor_bloqueada;
    case Evento::rechazo_bloqueada: return Clave::servidor_rechazo_bloqueada;
    case Evento::ocupado: return Clave::servidor_ocupado;
    case Evento::presentada: return Clave::servidor_presentada;
    case Evento::salio: return Clave::servidor_salio;
    case Evento::sin_respuesta: return Clave::servidor_sin_respuesta;
    case Evento::no_lee: return Clave::servidor_no_lee;
    case Evento::codigo_incorrecto: return Clave::servidor_codigo_incorrecto;
    case Evento::voz_conectada: return Clave::servidor_voz_conectada;
    case Evento::firma_invalida: return Clave::servidor_firma_invalida;
    case Evento::dueno_reclamado: return Clave::servidor_dueno_reclamado;
    case Evento::desplazada: return Clave::servidor_desplazada;
    case Evento::error_base: return Clave::servidor_error_guardar;
    case Evento::contrasena_incorrecta: return Clave::servidor_contrasena_incorrecta;
    case Evento::no_se_pudo_comprobar: return Clave::servidor_no_se_pudo_comprobar;
    case Evento::admin_nombrado: return Clave::servidor_admin_nombrado;
    case Evento::admin_quitado: return Clave::servidor_admin_quitado;
    case Evento::canal_borrado: return Clave::servidor_canal_borrado;
    case Evento::nombre_liberado: return Clave::servidor_nombre_liberado;
    case Evento::equipo_nuevo: return Clave::servidor_equipo_nuevo;
    case Evento::segundo_paso_incorrecto: return Clave::servidor_segundo_paso_incorrecto;
    case Evento::segundo_paso_bloqueado: return Clave::servidor_segundo_paso_bloqueado;
    case Evento::segundo_paso_configurado: return Clave::servidor_segundo_paso_configurado;
    case Evento::segundo_paso_quitado: return Clave::servidor_segundo_paso_quitado;
    case Evento::config_cambiada: return Clave::servidor_config_cambiada;
    case Evento::maximo_en_xp: return Clave::servidor_maximo_xp;
    case Evento::contrasena_rehecha: return Clave::servidor_contrasena_rehecha;
    case Evento::llave_clonada: return Clave::servidor_llave_clonada;
    case Evento::segundo_paso_permitido: return Clave::servidor_segundo_paso_permitido;
    case Evento::pase_invalido: return Clave::servidor_archivos_pase_invalido;
    case Evento::archivo_bloqueado: return Clave::servidor_archivos_bloqueado;
    case Evento::base_actualizada: return Clave::servidor_base_actualizada;
    case Evento::base_no_actualizada: return Clave::servidor_base_no_actualizada;
    case Evento::base_sin_caja: return Clave::servidor_base_sin_caja;
    case Evento::lista_anotada: return Clave::servidor_lista_anotada;
    case Evento::lista_negada: return Clave::servidor_lista_negada;
    case Evento::lista_sin_respuesta: return Clave::servidor_lista_sin_respuesta;
    case Evento::comprobacion_respondida: return Clave::servidor_comprobacion;
    case Evento::lista_danada: return Clave::servidor_lista_danada;
  }
  return Clave::servidor_conectada;
}

ventrik::Clave clave_de(ventrik::cifrado::ResultadoIdentidad resultado) {
  using ventrik::Clave;
  using ventrik::cifrado::ResultadoIdentidad;
  switch (resultado) {
    case ResultadoIdentidad::archivo_invalido: return Clave::servidor_error_clave_ilegible;
    case ResultadoIdentidad::error_lectura: return Clave::servidor_error_clave_lectura;
    case ResultadoIdentidad::error_escritura: return Clave::servidor_error_clave_escritura;
    case ResultadoIdentidad::falta_contrasena: return Clave::servidor_arranque_sin_consola;
    case ResultadoIdentidad::contrasena_incorrecta: return Clave::servidor_arranque_incorrecta;
    case ResultadoIdentidad::sin_memoria: return Clave::servidor_arranque_sin_memoria;
    case ResultadoIdentidad::boveda_de_otro_windows: return Clave::servidor_error_boveda_windows;
    case ResultadoIdentidad::boveda_danada: return Clave::servidor_error_boveda_danada;
    case ResultadoIdentidad::falta_boveda: return Clave::servidor_error_falta_boveda;
    case ResultadoIdentidad::falta_clave: return Clave::servidor_error_falta_clave;
    case ResultadoIdentidad::claves_distintas: return Clave::servidor_error_claves_distintas;
    case ResultadoIdentidad::cargada:
    case ResultadoIdentidad::creada:
    case ResultadoIdentidad::convertida:
    case ResultadoIdentidad::error_cifrado: break;
  }
  return Clave::servidor_error_cifrado;
}

ventrik::Clave clave_de(ventrik::servidor::Mudanza resultado) {
  using ventrik::Clave;
  using ventrik::servidor::Mudanza;
  switch (resultado) {
    case Mudanza::sin_servidor: return Clave::servidor_error_sin_servidor;
    case Mudanza::ya_hay_servidor: return Clave::servidor_error_ya_hay_servidor;
    case Mudanza::archivo_existe: return Clave::servidor_error_archivo_existe;
    case Mudanza::error_lectura: return Clave::servidor_error_respaldo_lectura;
    case Mudanza::error_escritura: return Clave::servidor_error_respaldo_escritura;
    case Mudanza::error_base: return Clave::servidor_error_base_respaldo;
    case Mudanza::base_grande: return Clave::servidor_error_base_grande;
    case Mudanza::contrasena_corta: return Clave::servidor_respaldo_corta;
    case Mudanza::contrasena: return Clave::servidor_respaldo_incorrecta;
    case Mudanza::sin_memoria: return Clave::servidor_respaldo_sin_memoria;
    case Mudanza::respaldo_danado: return Clave::servidor_respaldo_danado;
    case Mudanza::base_danada: return Clave::servidor_respaldo_base_danada;
    case Mudanza::base_nueva: return Clave::servidor_respaldo_base_nueva;
    case Mudanza::otro_esquema: return Clave::servidor_respaldo_otro_esquema;
    case Mudanza::cadena_danada: return Clave::servidor_cadena_danada;
    case Mudanza::cadena_de_otra_clave: return Clave::servidor_cadena_de_otra_clave;
    case Mudanza::clave_vieja_sin_borrar: return Clave::servidor_vieja_sin_borrar;
    case Mudanza::otro_cambio: return Clave::servidor_otro_cambio;
    case Mudanza::hecha:
    case Mudanza::error_cifrado: break;
  }
  return Clave::servidor_error_cifrado;
}

std::optional<ventrik::cifrado::CodigoDueno> cargar_o_crear_codigo(const std::wstring& archivo,
                                                                   bool& creado) {
  ventrik::cifrado::Secreto leido;
  const auto lectura = ventrik::leer_archivo(archivo, 256, leido);
  if (lectura == ventrik::LecturaArchivo::leido) {
    const std::string_view texto(reinterpret_cast<const char*>(leido.bytes().data()), leido.size());
    return ventrik::cifrado::leer_codigo_dueno(texto.substr(0, texto.find_last_not_of(" \r\n") + 1));
  }
  auto nuevo = ventrik::cifrado::CodigoDueno::generar();
  if (lectura != ventrik::LecturaArchivo::no_existe || !nuevo) {
    return std::nullopt;
  }
  const std::string texto = nuevo->a_texto();
  const auto bytes = gsl::make_span(reinterpret_cast<const std::uint8_t*>(texto.data()), texto.size());
  creado = ventrik::escribir_archivo_nuevo(archivo, bytes) == ventrik::EscrituraNueva::escrito;
  return creado ? nuevo : std::nullopt;
}

std::optional<ventrik::cifrado::Secreto> pedir_contrasena(std::string_view pregunta) {
  const HANDLE entrada = GetStdHandle(STD_INPUT_HANDLE);
  DWORD modo = 0;
  if (GetConsoleMode(entrada, &modo) == 0) {
    return std::nullopt;
  }
  escribir_linea(pregunta);
  if (SetConsoleMode(entrada, (modo & ~static_cast<DWORD>(ENABLE_ECHO_INPUT)) | ENABLE_LINE_INPUT) == 0) {
    return std::nullopt;
  }
  std::array<wchar_t, ventrik::protocolo::kMaximoBytesContrasena + 2> letras{};
  DWORD leidas = 0;
  bool bien = ReadConsoleW(entrada, letras.data(), static_cast<DWORD>(letras.size()), &leidas, nullptr) != 0;
  const std::wstring_view leido(letras.data(), bien ? std::min<std::size_t>(leidas, letras.size()) : 0);
  const std::wstring_view linea = leido.substr(0, leido.find_first_of(L"\r\n"));
  const int largo = static_cast<int>(linea.size());
  const int bytes = largo == 0 ? 0 : WideCharToMultiByte(CP_UTF8, 0, linea.data(), largo, nullptr, 0, nullptr, nullptr);
  std::optional<ventrik::cifrado::Secreto> escrita;
  if (bien && (largo == 0 || bytes > 0)) {
    escrita.emplace(static_cast<std::size_t>(bytes));
    WideCharToMultiByte(CP_UTF8, 0, linea.data(), largo, reinterpret_cast<char*>(escrita->bytes().data()), bytes,
                        nullptr, nullptr);
  }
  for (bool termino = leido.find(L'\n') != std::wstring_view::npos; bien && !termino;) {
    bien = ReadConsoleW(entrada, letras.data(), static_cast<DWORD>(letras.size()), &leidas, nullptr) != 0;
    termino = std::wstring_view(letras.data(), std::min<std::size_t>(leidas, letras.size())).find(L'\n') !=
              std::wstring_view::npos;
  }
  SetConsoleMode(entrada, modo);
  mbedtls_platform_zeroize(letras.data(), sizeof(letras));
  return escrita;
}

ventrik::cifrado::Secreto leer_cano() {
  const HANDLE entrada = GetStdHandle(STD_INPUT_HANDLE);
  ventrik::cifrado::Secreto leido(ventrik::protocolo::kMaximoEntradaPorCano + 1);
  std::size_t total = 0;
  DWORD leidos = 0;
  while (total < leido.size() && entrada != nullptr && entrada != INVALID_HANDLE_VALUE &&
         ReadFile(entrada, leido.bytes().data() + total, static_cast<DWORD>(leido.size() - total), &leidos,
                  nullptr) != 0 &&
         leidos > 0) {
    total += leidos;
  }
  return total < leido.size() ? ventrik::cifrado::copiar(leido.bytes().first(total)) : ventrik::cifrado::Secreto();
}

}

int wmain(int cantidad, wchar_t** argumentos) {
  ventrik::endurecer_carga_de_dll();
  ventrik::activar_dep();
  ventrik::proteger_el_monton();

  if (const auto firewall = ventrik::servidor::atender_opciones_de_firewall(cantidad, argumentos, false)) {
    return *firewall;
  }
  if (cantidad == 2 && std::wstring_view(argumentos[1]) == L"--upnp") {
    return ventrik::servidor::atender_pedido_upnp(leer_cano().bytes());
  }
  unsigned long salida_sin_administrador = 0;
  switch (ventrik::volver_a_abrir_sin_administrador(GetCommandLineW(), salida_sin_administrador)) {
    case ventrik::Reapertura::reabierto:
      return static_cast<int>(salida_sin_administrador);
    case ventrik::Reapertura::fallo:
      return salir(SalidaServidor::error);
    case ventrik::Reapertura::no_hace_falta:
      break;
  }

  if (cantidad == 3 && std::wstring_view(argumentos[1]) == L"--probar-puerto" &&
      !std::wstring_view(argumentos[2]).empty()) {
    const auto pedido = ventrik::protocolo::leer_probar_puerto(leer_cano().bytes());
    return pedido ? ventrik::servidor::probar_puerto(*pedido, ventrik::servidor::este_programa(), argumentos[2])
                  : salir(SalidaServidor::uso);
  }

  const ventrik::Idioma idioma = ventrik::idioma_de_windows();
  const auto texto = [&idioma](ventrik::Clave clave) {
    return std::string(ventrik::texto(idioma, clave));
  };
  if (!ventrik::windows_es_compatible()) {
    escribir_linea(texto(ventrik::Clave::aviso_windows_viejo));
    return 1;
  }

  std::wstring carpeta;
  std::uint16_t puerto = ventrik::red::kPuertoPredeterminado;
  bool puerto_pedido = false;
  bool solo_huella = false;
  bool local = false;
  bool nuevo_codigo = false;
  bool cambiar_contrasena = false;
  bool cambiar_arranque = false;
  bool cambiar_clave = false;
  bool crear = false;
  bool sin_consola = false;
  std::optional<bool> cifrar_historial;
  std::optional<ventrik::SegundoPaso> segundo_paso;
  std::string quitar_segundo_paso;
  std::string permitir_segundo_paso;
  std::string nombre;
  std::string liberar;
  std::wstring exportar;
  std::wstring importar;
  for (int i = 1; i < cantidad; ++i) {
    const std::wstring_view opcion = argumentos[i];
    const bool hay_valor = i + 1 < cantidad;
    const std::wstring_view valor = hay_valor ? argumentos[i + 1] : L"";
    if (opcion == L"--carpeta" && hay_valor) {
      carpeta = argumentos[++i];
      continue;
    }
    if (opcion == L"--exportar" && hay_valor && !valor.empty()) {
      exportar = argumentos[++i];
      continue;
    }
    if (opcion == L"--importar" && hay_valor && !valor.empty()) {
      importar = argumentos[++i];
      continue;
    }
    if (opcion == L"--cambiar-clave") {
      cambiar_clave = true;
      continue;
    }
    if (opcion == L"--crear") {
      crear = true;
      continue;
    }
    if (opcion == L"--sin-consola") {
      sin_consola = true;
      continue;
    }
    if (opcion == L"--nombre" && hay_valor && ventrik::es_nombre_valido(ventrik::a_utf8(argumentos[i + 1]))) {
      nombre = ventrik::a_utf8(argumentos[++i]);
      continue;
    }
    if (opcion == L"--liberar-nombre" && hay_valor && ventrik::es_nombre_valido(ventrik::a_utf8(argumentos[i + 1]))) {
      liberar = ventrik::a_utf8(argumentos[++i]);
      continue;
    }
    if (opcion == L"--nuevo-codigo-dueno") {
      nuevo_codigo = true;
      continue;
    }
    if (opcion == L"--contrasena") {
      cambiar_contrasena = true;
      continue;
    }
    if (opcion == L"--contrasena-arranque") {
      cambiar_arranque = true;
      continue;
    }
    if (opcion == L"--cifrar-historial" && (valor == L"si" || valor == L"sí" || valor == L"no")) {
      cifrar_historial = valor != L"no";
      ++i;
      continue;
    }
    if (opcion == L"--segundo-paso" && (valor == L"nadie" || valor == L"admins" || valor == L"todos")) {
      segundo_paso = valor == L"nadie"    ? ventrik::SegundoPaso::nadie
                     : valor == L"admins" ? ventrik::SegundoPaso::admins
                                           : ventrik::SegundoPaso::todos;
      ++i;
      continue;
    }
    if (opcion == L"--quitar-segundo-paso" && hay_valor) {
      quitar_segundo_paso = ventrik::a_utf8(argumentos[++i]);
      continue;
    }
    if (opcion == L"--permitir-segundo-paso" && hay_valor) {
      permitir_segundo_paso = ventrik::a_utf8(argumentos[++i]);
      continue;
    }
    if (opcion == L"--puerto" && hay_valor && ventrik::servidor::leer_puerto(argumentos[i + 1], puerto)) {
      puerto_pedido = true;
      ++i;
      continue;
    }
    if (opcion == ventrik::kOpcionSinAdministrador) {
      continue;
    }
    if (opcion == L"--huella") {
      solo_huella = true;
      continue;
    }
    if (opcion == L"--local") {
      local = true;
      continue;
    }
    escribir_linea(texto(ventrik::Clave::servidor_uso));
    escribir_linea(texto(ventrik::Clave::servidor_uso_huella));
    escribir_linea(texto(ventrik::Clave::servidor_uso_local));
    escribir_linea(texto(ventrik::Clave::servidor_uso_nombre));
    escribir_linea(texto(ventrik::Clave::servidor_uso_nuevo_codigo));
    escribir_linea(texto(ventrik::Clave::servidor_uso_liberar));
    escribir_linea(texto(ventrik::Clave::servidor_uso_contrasena));
    escribir_linea(texto(ventrik::Clave::servidor_uso_arranque));
    escribir_linea(texto(ventrik::Clave::servidor_uso_historial));
    escribir_linea(texto(ventrik::Clave::servidor_uso_exportar));
    escribir_linea(texto(ventrik::Clave::servidor_uso_importar));
    escribir_linea(texto(ventrik::Clave::servidor_uso_cambiar_clave));
    escribir_linea(texto(ventrik::Clave::servidor_uso_segundo_paso));
    escribir_linea(texto(ventrik::Clave::servidor_uso_quitar_segundo_paso));
    escribir_linea(texto(ventrik::Clave::servidor_uso_permitir_segundo_paso));
    escribir_linea(texto(ventrik::Clave::servidor_uso_crear));
    return salir(SalidaServidor::uso);
  }
  if (carpeta.empty()) {
    carpeta = ventrik::carpeta_de_datos(L"Servidor");
  }

  ventrik::cifrado::Inicio cifrado;
  if (!cifrado.ok()) {
    escribir_linea(texto(ventrik::Clave::servidor_error_cifrado));
    return 1;
  }
  ventrik::red::Inicio red;
  if (!red.ok()) {
    escribir_linea(texto(ventrik::Clave::servidor_error_red));
    return 1;
  }
  if (crear) {
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    const auto nuevo = ventrik::protocolo::leer_servidor_nuevo(leer_cano().bytes());
    using ventrik::servidor::Creado;
    switch (nuevo ? ventrik::servidor::crear_servidor(carpeta, *nuevo, texto(ventrik::Clave::canal_general))
                  : Creado::datos_rotos) {
      case Creado::hecho: return salir(SalidaServidor::bien);
      case Creado::datos_rotos: return salir(SalidaServidor::datos_rotos);
      case Creado::carpeta_ocupada: return salir(SalidaServidor::carpeta_ocupada);
      case Creado::error_escritura:
      case Creado::error_cifrado:
      case Creado::error_base: break;
    }
    return salir(SalidaServidor::error);
  }
  if (carpeta.empty() || !ventrik::crear_carpetas(carpeta)) {
    escribir_linea(texto(ventrik::Clave::servidor_error_carpeta) + " " + ventrik::a_utf8(carpeta));
    return 1;
  }
  if (sin_consola) {
    ruta_del_registro = carpeta + ventrik::protocolo::kArchivoRegistro;
    abrir_registro(false);
  }
  const bool corre = importar.empty() && exportar.empty() && !cambiar_clave && !solo_huella;
  const ventrik::Candado candado(corre ? carpeta + ventrik::protocolo::kArchivoCandado : std::wstring());
  if (corre && !candado.tomado()) {
    const DWORD error = GetLastError();
    const bool ocupada = error == ERROR_SHARING_VIOLATION || error == ERROR_ACCESS_DENIED;
    escribir_linea(texto(ocupada ? ventrik::Clave::servidor_ya_andando : ventrik::Clave::servidor_error_carpeta) + " " +
                   ventrik::a_utf8(carpeta));
    return ocupada ? salir(SalidaServidor::andando) : 1;
  }
  std::optional<ventrik::protocolo::EntradaPorCano> por_cano;
  const auto cano = [&por_cano, sin_consola]() -> ventrik::protocolo::EntradaPorCano& {
    if (!por_cano) {
      auto leida = sin_consola ? ventrik::protocolo::leer_entrada(leer_cano().bytes()) : std::nullopt;
      por_cano.emplace(leida ? std::move(*leida) : ventrik::protocolo::EntradaPorCano{});
    }
    return *por_cano;
  };
  const auto pedir = [&cano, sin_consola](const std::string& pregunta) -> std::optional<ventrik::cifrado::Secreto> {
    if (!sin_consola) {
      return pedir_contrasena(pregunta);
    }
    const ventrik::cifrado::Secreto& contrasena = cano().contrasena;
    return contrasena.size() == 0 ? std::nullopt
                                  : std::optional<ventrik::cifrado::Secreto>(ventrik::cifrado::copiar(contrasena.bytes()));
  };

  escribir_linea(texto(ventrik::Clave::servidor_titulo) + " " +
                 ventrik::a_texto(ventrik::kVersionPrograma));
  escribir_linea(texto(ventrik::Clave::servidor_carpeta) + " " + ventrik::a_utf8(carpeta));

  const auto pedir_dos_veces = [&texto, &pedir](ventrik::Clave pregunta) -> std::optional<ventrik::cifrado::Secreto> {
    auto primera = pedir(texto(pregunta));
    const auto segunda = primera ? pedir(texto(ventrik::Clave::servidor_repetir_contrasena)) : std::nullopt;
    if (!primera || !segunda) {
      escribir_linea(texto(ventrik::Clave::servidor_contrasena_sin_consola));
      return std::nullopt;
    }
    if (ventrik::cifrado::texto_de(*primera) != ventrik::cifrado::texto_de(*segunda)) {
      escribir_linea(texto(ventrik::Clave::servidor_contrasenas_distintas));
      return std::nullopt;
    }
    return primera;
  };
  const auto escribir_huella = [&texto](ventrik::Clave titulo, const ventrik::cifrado::Huella& huella) {
    escribir_linea("");
    escribir_linea(texto(titulo));
    escribir_linea("    " + huella.a_texto());
    escribir_linea(texto(ventrik::Clave::servidor_huella_explicacion));
  };
  using ventrik::servidor::Mudanza;
  const auto avisar_mudanza = [&texto](Mudanza resultado, const std::wstring& ruta) {
    const std::string minimo = std::to_string(ventrik::cifrado::kMinimoContrasena);
    escribir_linea(ventrik::con_datos(texto(clave_de(resultado)), {minimo}) +
                   (ruta.empty() ? std::string() : " " + ventrik::a_utf8(ruta)));
  };

  if (!importar.empty()) {
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    if (!ventrik::servidor::se_puede_importar(carpeta)) {
      avisar_mudanza(Mudanza::ya_hay_servidor, carpeta);
      return 1;
    }
    const auto contrasena = pedir(texto(ventrik::Clave::servidor_pedir_respaldo_importar));
    if (!contrasena) {
      escribir_linea(texto(ventrik::Clave::servidor_contrasena_sin_consola));
      return salir(SalidaServidor::contrasena);
    }
    const std::string_view arranque = sin_consola ? ventrik::cifrado::texto_de(cano().arranque) : std::string_view();
    const auto importado = ventrik::servidor::importar_servidor(
        carpeta, importar, ventrik::cifrado::texto_de(*contrasena), texto(ventrik::Clave::canal_general),
        arranque.empty() ? std::nullopt : std::optional<std::string_view>(arranque));
    const Mudanza resultado = importado.resultado;
    if (resultado != Mudanza::hecha) {
      avisar_mudanza(resultado, resultado == Mudanza::error_lectura ? importar
                                : resultado == Mudanza::ya_hay_servidor || resultado == Mudanza::error_escritura
                                    ? carpeta
                                    : std::wstring());
      return salir(resultado == Mudanza::contrasena ? SalidaServidor::contrasena : SalidaServidor::error);
    }
    escribir_linea(texto(arranque.empty() ? ventrik::Clave::servidor_importado
                                          : ventrik::Clave::servidor_importado_con_arranque));
    escribir_linea(texto(ventrik::Clave::servidor_importado_restaura));
    escribir_huella(ventrik::Clave::servidor_huella, *importado.huella);
    return 0;
  }

  const std::wstring archivo_base = carpeta + ventrik::servidor::kArchivoBase;
  const auto con_datos = ventrik::servidor::tiene_datos_guardados(archivo_base);
  if (!con_datos) {
    escribir_linea(texto(ventrik::Clave::servidor_error_base) + " " + ventrik::a_utf8(archivo_base));
    return 1;
  }
  if ((!exportar.empty() || cambiar_clave) && !ventrik::servidor::hay_servidor(carpeta)) {
    escribir_linea(texto(ventrik::Clave::servidor_error_sin_servidor) + " " + ventrik::a_utf8(carpeta));
    return 1;
  }
  auto cargada = ventrik::cifrado::cargar_o_crear_identidad(carpeta, std::nullopt, *con_datos);
  if (cargada.resultado == ventrik::cifrado::ResultadoIdentidad::falta_contrasena) {
    const auto contrasena = sin_consola ? std::optional<ventrik::cifrado::Secreto>(
                                              ventrik::cifrado::copiar(cano().arranque.bytes()))
                                        : pedir_contrasena(texto(ventrik::Clave::servidor_pedir_arranque));
    if (contrasena && contrasena->size() > 0) {
      cargada =
          ventrik::cifrado::cargar_o_crear_identidad(carpeta, ventrik::cifrado::texto_de(*contrasena), *con_datos);
    }
  }
  if (!cargada.identidad || !cargada.boveda) {
    escribir_linea(texto(clave_de(cargada.resultado)) +
                   (cargada.archivo.empty() ? std::string() : " " + ventrik::a_utf8(cargada.archivo)));
    return salir(cargada.resultado == ventrik::cifrado::ResultadoIdentidad::falta_contrasena ||
                         cargada.resultado == ventrik::cifrado::ResultadoIdentidad::contrasena_incorrecta
                     ? SalidaServidor::arranque
                     : SalidaServidor::error);
  }
  if (cargada.vieja_sin_borrar) {
    escribir_linea(texto(ventrik::Clave::servidor_vieja_sin_borrar) + " " +
                   ventrik::a_utf8(carpeta + ventrik::cifrado::kArchivoClaveVieja));
  } else if (cargada.resultado != ventrik::cifrado::ResultadoIdentidad::cargada) {
    escribir_linea(texto(cargada.resultado == ventrik::cifrado::ResultadoIdentidad::creada
                             ? ventrik::Clave::servidor_clave_creada
                             : ventrik::Clave::servidor_clave_convertida));
  }
  if (!ventrik::servidor::limpiar_restos(carpeta)) {
    escribir_linea(texto(ventrik::Clave::servidor_anterior_sin_borrar) + " " + ventrik::a_utf8(carpeta));
  }
  if (cambiar_arranque) {
    const auto nueva = pedir_dos_veces(ventrik::Clave::servidor_nueva_arranque);
    if (!nueva) {
      return 1;
    }
    const std::string_view escrita = ventrik::cifrado::texto_de(*nueva);
    if (!escrita.empty() && ventrik::cantidad_de_letras(escrita) < ventrik::cifrado::kMinimoContrasena) {
      escribir_linea(ventrik::con_datos(texto(ventrik::Clave::servidor_arranque_corta),
                                        {std::to_string(ventrik::cifrado::kMinimoContrasena)}));
      return 1;
    }
    const std::wstring archivo_boveda = carpeta + ventrik::cifrado::kArchivoBoveda;
    const auto boveda = cargada.boveda->armar_archivo(
        escrita.empty() ? std::nullopt : std::optional<std::string_view>(escrita));
    if (!boveda || !ventrik::escribir_archivo_completo(archivo_boveda, *boveda)) {
      escribir_linea(texto(ventrik::Clave::servidor_error_arranque) + " " + ventrik::a_utf8(archivo_boveda));
      return 1;
    }
    escribir_linea(texto(escrita.empty() ? ventrik::Clave::servidor_arranque_quitada
                                         : ventrik::Clave::servidor_arranque_puesta));
    if (!escrita.empty()) {
      escribir_linea(texto(ventrik::Clave::servidor_arranque_copias_viejas));
    }
  }
  if (cambiar_clave) {
    const auto cambio = ventrik::servidor::cambiar_clave(carpeta, *cargada.identidad, *cargada.boveda);
    const Mudanza resultado = cambio.resultado;
    if (resultado != Mudanza::hecha) {
      escribir_linea(texto(ventrik::Clave::servidor_clave_sin_cambiar));
      const wchar_t* archivo = resultado == Mudanza::clave_vieja_sin_borrar ? ventrik::cifrado::kArchivoClaveVieja
                               : resultado == Mudanza::error_escritura      ? L""
                                                                            : ventrik::servidor::kArchivoCadena;
      avisar_mudanza(resultado, resultado == Mudanza::error_cifrado ? std::wstring() : carpeta + archivo);
      return 1;
    }
    escribir_linea(texto(ventrik::Clave::servidor_clave_cambiada));
    escribir_linea(texto(ventrik::Clave::servidor_clave_cambiada_respaldos));
    if (cambio.anterior_sin_borrar) {
      escribir_linea(texto(ventrik::Clave::servidor_anterior_sin_borrar) + " " + ventrik::a_utf8(carpeta));
    }
    escribir_huella(ventrik::Clave::servidor_huella_nueva, *cambio.huella);
    return 0;
  }
  escribir_huella(ventrik::Clave::servidor_huella, cargada.identidad->huella());
  if (solo_huella) {
    return 0;
  }
  auto cadena = ventrik::servidor::leer_cadena_guardada(carpeta, cargada.identidad->huella());
  if (cadena.resultado != Mudanza::hecha) {
    avisar_mudanza(cadena.resultado, carpeta + ventrik::servidor::kArchivoCadena);
  }
  if (!exportar.empty()) {
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    if (GetFileAttributesW(exportar.c_str()) != INVALID_FILE_ATTRIBUTES) {
      avisar_mudanza(Mudanza::archivo_existe, exportar);
      return 1;
    }
    const auto contrasena = pedir_dos_veces(ventrik::Clave::servidor_pedir_respaldo);
    if (!contrasena) {
      return 1;
    }
    const Mudanza resultado = ventrik::servidor::exportar_servidor(carpeta, *cargada.identidad, *cargada.boveda,
                                                                   exportar, ventrik::cifrado::texto_de(*contrasena));
    if (resultado != Mudanza::hecha) {
      avisar_mudanza(resultado, resultado == Mudanza::archivo_existe || resultado == Mudanza::error_escritura
                                    ? exportar
                                : resultado == Mudanza::error_base ? archivo_base
                                                                   : std::wstring());
      return 1;
    }
    escribir_linea(texto(ventrik::Clave::servidor_exportado) + " " + ventrik::a_utf8(exportar));
    return 0;
  }
  escribir_linea("");
  auto clave_historial = cargada.boveda->derivar(ventrik::cifrado::kEtiquetaHistorial);
  auto clave_segundo_paso = cargada.boveda->derivar(ventrik::cifrado::kEtiquetaTotp);
  auto clave_archivos = cargada.boveda->derivar(ventrik::cifrado::kEtiquetaArchivos);
  auto clave_invitaciones = cargada.boveda->derivar(ventrik::cifrado::kEtiquetaInvitaciones);
  cargada.boveda.reset();
  if (!clave_historial || !clave_segundo_paso || !clave_archivos || !clave_invitaciones) {
    escribir_linea(texto(ventrik::Clave::servidor_error_cifrado));
    return 1;
  }

  ventrik::servidor::Opciones opciones;
  if (cambiar_contrasena) {
    const auto nueva = pedir_dos_veces(ventrik::Clave::servidor_pedir_contrasena);
    if (!nueva) {
      return 1;
    }
    opciones.poner_contrasena = nueva->size() == 0
                                    ? std::optional<std::string>(std::string())
                                    : ventrik::servidor::guardar_contrasena(ventrik::cifrado::texto_de(*nueva));
    if (!opciones.poner_contrasena) {
      escribir_linea(texto(ventrik::Clave::servidor_error_contrasena));
      return 1;
    }
  }
  const std::wstring archivo_codigo = carpeta + L"\\codigo_dueno.txt";
  opciones.escuchar = {local ? 0x7F000001u : 0u, puerto};
  opciones.puerto_de_la_config = !puerto_pedido;
  opciones.archivo_base = archivo_base;
  opciones.archivo_publico = carpeta + ventrik::protocolo::kArchivoPublico;
  opciones.archivos.carpeta = carpeta + ventrik::servidor::kSubcarpetaArchivos;
  ventrik::antivirus::Opciones clamav;
  clamav.clamav = {ventrik::antivirus::carpeta_de_programas(ventrik::antivirus::kCarpetaClamav),
                   ventrik::antivirus::huellas_de_clamav()};
  clamav.carpeta_base = ventrik::antivirus::carpeta_base_de_la_pc();
  ventrik::servidor::usar_clamav(opciones.archivos, std::move(clamav), !ventrik::es_windows_xp());
  opciones.cifrar_historial = cifrar_historial;
  opciones.segundo_paso = segundo_paso;
  opciones.quitar_segundo_paso = quitar_segundo_paso;
  opciones.permitir_segundo_paso = permitir_segundo_paso;
  opciones.en_xp = ventrik::es_windows_xp();
  opciones.nombre_general = texto(ventrik::Clave::canal_general);
  opciones.nombre_servidor = nombre;
  opciones.nombre_de_fabrica = texto(ventrik::Clave::servidor_nombre_de_fabrica);
  opciones.quitar_dueno = nuevo_codigo;
  opciones.liberar_nombre = liberar;
  opciones.cadena = std::move(cadena.cadena);
  SYSTEM_INFO sistema = {};
  GetSystemInfo(&sistema);
  opciones.proteccion = ventrik::servidor::proteccion_para(sistema.dwNumberOfProcessors);
  if (local) {
    opciones.identidades_nuevas_por_ip = opciones.identidades_nuevas_por_hora = INT_MAX;
  } else {
    opciones.programa_upnp = ventrik::servidor::este_programa();
    opciones.carpeta_upnp = carpeta;
  }
  if (nuevo_codigo && !DeleteFileW(archivo_codigo.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND) {
    escribir_linea(texto(ventrik::Clave::servidor_error_codigo) + " " + ventrik::a_utf8(archivo_codigo));
    return 1;
  }
  Manija evento(nullptr, &CloseHandle);
  HANDLE espera = nullptr;
  const auto soltar_espera = gsl::finally([&espera] {
    if (espera != nullptr) {
      UnregisterWaitEx(espera, INVALID_HANDLE_VALUE);
    }
  });
  ventrik::servidor::Registro registro(escribir_linea,
                                      texto(ventrik::Clave::servidor_avisos_perdidos));
  const auto avisar = [&texto, &registro, &archivo_codigo](ventrik::servidor::Evento evento,
                                                           const ventrik::red::Direccion& origen,
                                                           const std::string& nombre) {
    if (evento == ventrik::servidor::Evento::conectada) {
      return;
    }
    if (evento == ventrik::servidor::Evento::dueno_reclamado) {
      DeleteFileW(archivo_codigo.c_str());
    }
    if (evento == ventrik::servidor::Evento::error_base || evento == ventrik::servidor::Evento::maximo_en_xp ||
        evento == ventrik::servidor::Evento::contrasena_rehecha || evento == ventrik::servidor::Evento::base_sin_caja ||
        evento == ventrik::servidor::Evento::lista_danada) {
      registro.agregar(texto(clave_de(evento)));
      return;
    }
    if (evento == ventrik::servidor::Evento::archivo_bloqueado || evento == ventrik::servidor::Evento::base_actualizada ||
        evento == ventrik::servidor::Evento::base_no_actualizada) {
      const bool sin_motivo = evento == ventrik::servidor::Evento::base_no_actualizada && nombre.empty();
      registro.agregar(ventrik::con_datos(texto(clave_de(evento)),
                                          {sin_motivo ? texto(ventrik::Clave::servidor_base_sin_motivo) : nombre}));
      return;
    }
    const std::string ip = ventrik::red::a_texto(origen);
    registro.agregar(nombre.empty() ? texto(clave_de(evento)) + " " + ip
                                    : ventrik::con_datos(texto(clave_de(evento)), {nombre, ip}));
  };
  ventrik::servidor::Servidor servidor(*cargada.identidad, opciones, avisar);
  servidor.clave_del_historial(std::move(*clave_historial));
  servidor.clave_del_segundo_paso(std::move(*clave_segundo_paso));
  servidor.clave_de_archivos(std::move(*clave_archivos));
  servidor.clave_de_invitaciones(std::move(*clave_invitaciones));
  if (!servidor.escuchar()) {
    escribir_linea(servidor.falta_la_placa()
                       ? texto(ventrik::Clave::placa_no_existe)
                       : servidor.base_abierta()
                             ? texto(ventrik::Clave::servidor_error_puerto) + " " + std::to_string(servidor.puerto())
                             : texto(ventrik::Clave::servidor_error_base) + " " + ventrik::a_utf8(opciones.archivo_base));
    if (servidor.base_abierta() && opciones.poner_contrasena) {
      escribir_linea(texto(ventrik::Clave::servidor_contrasena_guardada));
    }
    if (!servidor.base_abierta() && opciones.cifrar_historial) {
      escribir_linea(texto(ventrik::Clave::servidor_error_historial));
    }
    return 1;
  }
  escribir_linea(texto(ventrik::Clave::servidor_nombre) + " " + servidor.nombre());
  if (servidor.tipo_de_placa() == ventrik::red::TipoDePlaca::zerotier) {
    escribir_linea(texto(ventrik::Clave::placa_zerotier));
  } else if (servidor.tipo_de_placa() == ventrik::red::TipoDePlaca::tailscale) {
    escribir_linea(texto(ventrik::Clave::placa_tailscale));
  }
  escribir_linea(texto(servidor.pide_contrasena() ? ventrik::Clave::servidor_con_contrasena
                                                  : ventrik::Clave::servidor_sin_contrasena));
  escribir_linea(texto(servidor.historial_cifrado() ? ventrik::Clave::servidor_historial_cifrado
                                                    : ventrik::Clave::servidor_historial_sin_cifrar));
  constexpr ventrik::Clave kSegundoPaso[] = {ventrik::Clave::servidor_segundo_paso_nadie,
                                             ventrik::Clave::servidor_segundo_paso_admins,
                                             ventrik::Clave::servidor_segundo_paso_todos};
  escribir_linea(texto(kSegundoPaso[servidor.seguridad().opciones[ventrik::Opcion::segundo_paso] % 3]));
  if (servidor.maximo_en_xp()) {
    escribir_linea(texto(ventrik::Clave::servidor_maximo_xp));
  }
  if (!quitar_segundo_paso.empty()) {
    escribir_linea(servidor.segundo_paso_quitado().empty()
                       ? ventrik::con_datos(texto(ventrik::Clave::servidor_sin_segundo_paso_que_quitar), {quitar_segundo_paso})
                       : ventrik::con_datos(texto(ventrik::Clave::servidor_segundo_paso_quitado_a),
                                            {servidor.segundo_paso_quitado()}));
  }
  if (!permitir_segundo_paso.empty()) {
    escribir_linea(servidor.segundo_paso_permitido().empty()
                       ? ventrik::con_datos(texto(ventrik::Clave::servidor_sin_identidad_que_permitir), {permitir_segundo_paso})
                       : ventrik::con_datos(texto(ventrik::Clave::servidor_segundo_paso_permitido_a),
                                            {servidor.segundo_paso_permitido()}));
  }
  if (servidor.tiene_dueno()) {
    DeleteFileW(archivo_codigo.c_str());
  } else {
    bool codigo_creado = false;
    const auto codigo = cargar_o_crear_codigo(archivo_codigo, codigo_creado);
    if (!codigo) {
      escribir_linea(texto(ventrik::Clave::servidor_error_codigo) + " " + ventrik::a_utf8(archivo_codigo));
      return 1;
    }
    servidor.codigo_para_reclamar(codigo);
    const bool mostrar = codigo_creado && !sin_consola;
    escribir_linea(mostrar ? texto(ventrik::Clave::servidor_codigo_dueno)
                           : texto(ventrik::Clave::servidor_codigo_dueno_en));
    escribir_linea("    " + (mostrar ? codigo->a_texto() : ventrik::a_utf8(archivo_codigo)));
  }
  evento.reset(CreateEventW(nullptr, TRUE, FALSE, ventrik::protocolo::evento_de(carpeta).c_str()));
  if (!evento || GetLastError() == ERROR_ALREADY_EXISTS) {
    escribir_linea(texto(ventrik::Clave::servidor_ya_andando) + " " + ventrik::a_utf8(carpeta));
    return salir(SalidaServidor::andando);
  }
  if (RegisterWaitForSingleObject(&espera, evento.get(), al_detener, nullptr, INFINITE, WT_EXECUTEONLYONCE) == 0) {
    escribir_linea(texto(ventrik::Clave::servidor_error_evento));
    return 1;
  }
  escribir_linea("");
  escribir_linea(texto(ventrik::Clave::servidor_puerto) + " " + std::to_string(servidor.puerto()));
  escribir_linea(texto(ventrik::Clave::servidor_salir));
  SetConsoleCtrlHandler(al_cortar, TRUE);
  servidor.correr(seguir_corriendo);
  registro.agregar(texto(ventrik::Clave::servidor_cerrando));
  return 0;
}

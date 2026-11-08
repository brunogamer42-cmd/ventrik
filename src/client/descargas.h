#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "common/protocol/pedidos.h"

namespace ventrik::cliente {
constexpr wchar_t kExtensionParte[] = L".parte";
constexpr std::size_t kMaximoRepetidos = 99;

std::wstring carpeta_de_descargas_de_fabrica(std::wstring_view nombre_en_xp);

std::optional<std::wstring> ruta_para_guardar(const std::wstring& carpeta, std::string_view nombre,
                                              const std::function<bool(const std::wstring&)>& existe);

bool existe_archivo(const std::wstring& ruta);

std::string nombre_de_ruta(const std::wstring& ruta);

bool es_peligroso_en_windows(const std::wstring& ruta);

bool marcar_de_internet(const std::wstring& ruta);

bool abrir_archivo(void* ventana, const std::wstring& ruta);

bool en_otro_hilo_con_com(std::function<void()> tarea);

bool mostrar_en_carpeta(const std::wstring& ruta);

bool se_baja_solo(const protocolo::Adjunto& adjunto, std::uint64_t tope, std::uint64_t bajado_hoy);

}

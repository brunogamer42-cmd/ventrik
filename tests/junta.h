#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <windows.h>
#include <winioctl.h>

inline bool hacer_union(const std::wstring& punto, const std::wstring& destino) {
  const std::wstring sustituto = L"\\??\\" + destino;
  const auto largo = static_cast<std::uint16_t>(sustituto.size() * sizeof(wchar_t));
  std::vector<std::uint16_t> datos = {static_cast<std::uint16_t>(IO_REPARSE_TAG_MOUNT_POINT & 0xFFFF),
                                      static_cast<std::uint16_t>(IO_REPARSE_TAG_MOUNT_POINT >> 16),
                                      static_cast<std::uint16_t>(12 + largo),
                                      0,
                                      0,
                                      largo,
                                      static_cast<std::uint16_t>(largo + 2),
                                      0};
  for (const wchar_t letra : sustituto) {
    datos.push_back(static_cast<std::uint16_t>(letra));
  }
  datos.push_back(0);
  datos.push_back(0);
  CreateDirectoryW(punto.c_str(), nullptr);
  const HANDLE h = CreateFileW(punto.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                               FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return false;
  }
  DWORD devueltos = 0;
  const BOOL bien = DeviceIoControl(h, FSCTL_SET_REPARSE_POINT, datos.data(),
                                    static_cast<DWORD>(datos.size() * sizeof(std::uint16_t)), nullptr, 0, &devueltos,
                                    nullptr);
  CloseHandle(h);
  return bien != 0;
}

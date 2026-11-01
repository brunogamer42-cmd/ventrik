#pragma once

#include <string>

namespace ventrik {

struct RevisionDeCarpeta {
  std::wstring ruta;
  bool existe = false;
  bool de_red = false;
  bool ocupada = false;
  bool pendrive = false;
  bool sin_ntfs = false;
  bool onedrive = false;
};

bool es_ntfs(const std::wstring& carpeta);
RevisionDeCarpeta revisar_carpeta(const std::wstring& carpeta);

inline bool sirve(const RevisionDeCarpeta& revision) {
  return revision.existe && !revision.de_red && !revision.ocupada;
}

}

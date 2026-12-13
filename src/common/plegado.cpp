#include "common/plegado.h"
#include "common/plegado_tabla.h"
#include "common/texto.h"
#include "common/utf.h"
#include <windows.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ventrik {
namespace {

constexpr LetraParecida kMinusculasParecidas[] = {
    {0x03B7, 'N'}, {0x03BD, 'V'}, {0x03C5, 'U'}, {0x03C9, 'W'}, {0x0433, 'R'}, {0x043F, 'N'},
    {0x044C, 'B'}, {0x0501, 'D'}, {0x0578, 'N'}, {0x057D, 'U'}, {0x0585, 'O'}};

bool es_mitad(wchar_t valor, std::uint32_t desde, std::uint32_t hasta) {
  const std::uint32_t codigo = static_cast<std::uint32_t>(valor);
  return codigo >= desde && codigo <= hasta;
}

std::uint32_t punto(wchar_t alto, wchar_t bajo) {
  return 0x10000u + ((static_cast<std::uint32_t>(alto) - 0xD800u) << 10) +
         (static_cast<std::uint32_t>(bajo) - 0xDC00u);
}

template <std::size_t N>
wchar_t parecida(const LetraParecida (&tabla)[N], wchar_t valor) {
  const std::uint32_t codigo32 = static_cast<std::uint32_t>(valor);
  if (codigo32 > 0xFFFFu) {
    return valor;
  }
  const std::uint16_t codigo = static_cast<std::uint16_t>(codigo32);
  const LetraParecida* fin = tabla + N;
  const auto encontrada = std::lower_bound(tabla, fin, codigo,
    [](const LetraParecida& entrada, std::uint16_t buscado) { return entrada.codigo < buscado; });
  return (encontrada != fin && encontrada->codigo == codigo)
    ? static_cast<wchar_t>(encontrada->letra) : valor;
}

wchar_t matematica(std::uint32_t valor) {
  if (valor >= kPrimeraLetraMatematica && valor <= kUltimaLetraMatematica) {
    return static_cast<wchar_t>(static_cast<std::uint32_t>(L'A') +
      ((valor - kPrimeraLetraMatematica) % 52u) % 26u);
  }
  if (valor >= kPrimerNumeroMatematico && valor <= kUltimoNumeroMatematico) {
    return static_cast<wchar_t>(static_cast<std::uint32_t>(L'0') +
      ((valor - kPrimerNumeroMatematico) % 10u));
  }
  return L'\0';
}

}

Plegado plegar(std::string_view texto) {
  try {
    if (texto.empty() || texto.size() > kMaximoBytesPlegado || !es_utf8_valido(texto)) {
      return Plegado{};
    }
    std::wstring minusculas = a_utf16(texto);
    for (wchar_t& letra : minusculas) letra = parecida(kMinusculasParecidas, letra);
    std::wstring plano = nombre_para_comparar(a_utf8(minusculas));
    if (plano.empty()) {
      return Plegado{};
    }
    std::vector<WORD> tipos_ctype1(plano.size());
    std::vector<WORD> tipos3(plano.size());
    const int largo = static_cast<int>(plano.size());
    if (GetStringTypeW(CT_CTYPE1, plano.c_str(), largo, tipos_ctype1.data()) == 0 ||
        GetStringTypeW(CT_CTYPE3, plano.c_str(), largo, tipos3.data()) == 0) {
      return Plegado{};
    }
    std::vector<wchar_t> sin_acentos;
    std::vector<WORD> tipos1;
    sin_acentos.reserve(plano.size());
    tipos1.reserve(plano.size());
    for (std::size_t indice = 0; indice < plano.size(); ++indice) {
      if ((tipos3[indice] & (C3_NONSPACING | C3_DIACRITIC)) != 0) {
        continue;
      }
      sin_acentos.push_back(plano[indice]);
      tipos1.push_back(tipos_ctype1[indice]);
    }
    Plegado resultado;
    bool espacio = false;
    for (std::size_t i = 0; i < sin_acentos.size(); ++i) {
      if ((tipos1[i] & C1_SPACE) != 0) {
        espacio = !resultado.busqueda.empty();
      } else {
        if (espacio) {
          resultado.busqueda.push_back(L' ');
          espacio = false;
        }
        resultado.busqueda.push_back(sin_acentos[i]);
      }
    }
    for (std::size_t i = 0; i < sin_acentos.size();) {
      if (es_mitad(sin_acentos[i], 0xD800u, 0xDBFFu) && i + 1 < sin_acentos.size() &&
          es_mitad(sin_acentos[i + 1], 0xDC00u, 0xDFFFu)) {
        resultado.base.push_back(sin_acentos[i]);
        resultado.base.push_back(sin_acentos[i + 1]);
        i += 2;
      } else {
        if (!es_mitad(sin_acentos[i], 0xD800u, 0xDFFFu) &&
            (tipos1[i] & (C1_ALPHA | C1_DIGIT)) != 0) {
          resultado.base.push_back(sin_acentos[i]);
        }
        ++i;
      }
    }
    for (std::size_t i = 0; i < resultado.base.size();) {
      if (es_mitad(resultado.base[i], 0xD800u, 0xDBFFu) && i + 1 < resultado.base.size() &&
          es_mitad(resultado.base[i + 1], 0xDC00u, 0xDFFFu)) {
        const wchar_t letra = matematica(punto(resultado.base[i], resultado.base[i + 1]));
        if (letra != L'\0') {
          resultado.forma_de_letras.push_back(letra == L'0' ? L'O' : (letra == L'L' ? L'I' : letra));
        } else {
          resultado.forma_de_letras.push_back(resultado.base[i]);
          resultado.forma_de_letras.push_back(resultado.base[i + 1]);
        }
        i += 2;
      } else {
        const wchar_t parecida_a = parecida(kLetrasParecidas, resultado.base[i]);
        resultado.forma_de_letras.push_back(parecida_a == L'0' ? L'O' : (parecida_a == L'L' ? L'I' : parecida_a));
        ++i;
      }
    }
    for (wchar_t valor : resultado.forma_de_letras) {
      const std::uint32_t codigo = static_cast<std::uint32_t>(valor);
      if (codigo >= static_cast<std::uint32_t>(L'0') && codigo <= static_cast<std::uint32_t>(L'9')) {
        const std::size_t indice = static_cast<std::size_t>(codigo - static_cast<std::uint32_t>(L'0'));
        resultado.forma.push_back(static_cast<wchar_t>(kNumerosParecidos[indice]));
      } else {
        resultado.forma.push_back(valor == L'L' ? L'I' : valor);
      }
    }
    return resultado;
  } catch (...) {
    return Plegado{};
  }
}

Parecido parecido(const Plegado& uno, const Plegado& otro) {
  if (uno.forma.empty() || uno.forma != otro.forma) return Parecido::distintos;
  if (uno.base == otro.base) return Parecido::iguales;
  if (uno.forma_de_letras == otro.forma_de_letras) return Parecido::imitacion;
  return Parecido::se_parece;
}

bool cero_disfrazado(std::wstring_view base) {
  const auto es_numero = [](wchar_t letra) { return letra >= L'0' && letra <= L'9'; };
  bool hay_cero = false;
  for (std::size_t i = 0; i < base.size(); ++i) {
    if (base[i] != L'0') continue;
    if ((i > 0 && es_numero(base[i - 1])) || (i + 1 < base.size() && es_numero(base[i + 1]))) return false;
    hay_cero = true;
  }
  return hay_cero;
}

bool mezcla_alfabetos(std::wstring_view texto) {
  unsigned alfabetos = 0;
  for (const wchar_t letra : texto) {
    if ((letra >= L'A' && letra <= L'Z') || (letra >= L'a' && letra <= L'z') || (letra >= 0x00C0 && letra <= 0x024F)) {
      alfabetos |= 1u;
    } else if (letra >= 0x0370 && letra <= 0x03FF) {
      alfabetos |= 2u;
    } else if (letra >= 0x0400 && letra <= 0x04FF) {
      alfabetos |= 4u;
    }
  }
  return alfabetos != 0 && (alfabetos & (alfabetos - 1)) != 0;
}

}

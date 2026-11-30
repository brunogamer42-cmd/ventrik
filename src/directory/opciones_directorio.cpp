#include "directory/opciones_directorio.h"

#include "common/protocol/caminos.h"
#include "common/sin_administrador.h"
#include "common/utf.h"
#include "server/firewall.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <variant>
#include <vector>

namespace ventrik::directorio {

namespace {

LineaDeComandos uso() {
  LineaDeComandos linea;
  linea.pedido = Pedido::uso;
  return linea;
}

}

LineaDeComandos leer_linea_de_comandos(int cantidad, wchar_t** argumentos) {
  LineaDeComandos linea;
  std::vector<std::wstring_view> vistos;

  for (int i = 1; i < cantidad; ++i) {
    std::wstring_view opcion(argumentos[i]);

    if (opcion != L"--relay") {
      for (const auto& visto : vistos) {
        if (visto == opcion) return uso();
      }
      vistos.push_back(opcion);
    }

    if (opcion == L"--sin-consola") {
      linea.opciones.sin_consola = true;
      continue;
    }

    if (opcion == kOpcionSinAdministrador) {
      continue;
    }

    if (opcion == L"--puerto" || opcion == L"--carpeta" || opcion == L"--direccion" || opcion == L"--relay") {
      if (i + 1 >= cantidad) return uso();
      std::wstring_view valor(argumentos[++i]);

      if (opcion == L"--puerto") {
        std::uint16_t puerto = 0;
        if (!servidor::leer_puerto(valor, puerto) || puerto < 1024) return uso();
        linea.opciones.escuchar.puerto = puerto;
      } else if (opcion == L"--carpeta") {
        if (valor.empty()) return uso();
        linea.opciones.carpeta = std::wstring(valor.data(), valor.size());
      } else if (opcion == L"--direccion") {
        if (valor.empty() || valor.size() > static_cast<std::size_t>(253)) return uso();
        for (const wchar_t caracter : valor) {
          if (caracter < L'!' || caracter > L'~') return uso();
        }
        linea.opciones.direccion_publica = a_utf8(std::wstring(valor.data(), valor.size()));
      } else {
        if (linea.opciones.relays_propios.size() >= kMaximoRelaysPropios) return uso();
        const auto leido = protocolo::leer_enlace(a_utf8(std::wstring(valor.data(), valor.size())),
                                                  protocolo::ReglasDeEnlace{});
        if (!leido) return uso();
        const auto* relay = std::get_if<protocolo::EnlaceDeRelay>(&*leido);
        if (relay == nullptr) return uso();
        linea.opciones.relays_propios.push_back(*relay);
      }
    } else {
      return uso();
    }
  }

  return linea;
}

}

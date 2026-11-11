#include "relay/opciones.h"

#include "common/sin_administrador.h"
#include "common/utf.h"
#include "server/firewall.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace ventrik::relay {

namespace {

std::optional<std::uint64_t> numero(std::wstring_view texto, std::uint64_t minimo, std::uint64_t maximo) {
  if (texto.empty() || texto.size() > static_cast<std::size_t>(9)) {
    return std::nullopt;
  }
  std::uint64_t valor = 0;
  for (wchar_t caracter : texto) {
    if (caracter < L'0' || caracter > L'9') {
      return std::nullopt;
    }
    valor = valor * 10 + static_cast<std::uint64_t>(caracter - L'0');
  }
  if (valor < minimo || valor > maximo) {
    return std::nullopt;
  }
  return valor;
}

}

servidor::OpcionesProteccion proteccion_del_relay() {
  SYSTEM_INFO sistema{};
  GetSystemInfo(&sistema);
  servidor::OpcionesProteccion opciones = servidor::proteccion_para(sistema.dwNumberOfProcessors);
  opciones.rafaga_por_bloque_24 = 32;
  opciones.conexiones_por_segundo_por_bloque_24 = 4;
  return opciones;
}

LineaDeComandos leer_linea_de_comandos(int cantidad, wchar_t** argumentos) {
  LineaDeComandos linea;
  linea.pedido = Pedido::correr;
  std::vector<std::wstring_view> vistas;

  for (int i = 1; i < cantidad; ++i) {
    std::wstring_view opcion(argumentos[i]);

    for (std::wstring_view vista : vistas) {
      if (vista == opcion) {
        return LineaDeComandos{};
      }
    }
    vistas.push_back(opcion);

    if (opcion == L"--sin-consola") {
      linea.opciones.sin_consola = true;
    } else if (opcion == std::wstring_view(kOpcionSinAdministrador)) {
    } else {
      if (i + 1 >= cantidad) {
        return LineaDeComandos{};
      }
      ++i;
      std::wstring_view valor(argumentos[i]);

      if (opcion == L"--puerto") {
        std::uint16_t puerto = 0;
        if (!servidor::leer_puerto(valor, puerto) || puerto < 1024) {
          return LineaDeComandos{};
        }
        linea.opciones.escuchar.puerto = puerto;
      } else if (opcion == L"--carpeta") {
        if (valor.empty()) {
          return LineaDeComandos{};
        }
        linea.opciones.carpeta.assign(valor.data(), valor.size());
      } else if (opcion == L"--direccion") {
        if (valor.empty() || valor.size() > static_cast<std::size_t>(253)) {
          return LineaDeComandos{};
        }
        for (wchar_t caracter : valor) {
          if (caracter < L'!' || caracter > L'~') {
            return LineaDeComandos{};
          }
        }
        linea.opciones.direccion_publica = a_utf8(valor);
      } else if (opcion == L"--servidores") {
        const std::optional<std::uint64_t> n = numero(valor, 1, 256);
        if (!n) {
          return LineaDeComandos{};
        }
        const std::size_t servidores = static_cast<std::size_t>(*n);
        linea.opciones.servidores = servidores;
        linea.opciones.casi_lleno = servidores * 3 / 4;
        linea.opciones.muy_lleno = servidores * 9 / 10;
      } else if (opcion == L"--personas") {
        const std::optional<std::uint64_t> n = numero(valor, 1, 64);
        if (!n) {
          return LineaDeComandos{};
        }
        linea.opciones.personas = static_cast<std::uint16_t>(*n);
      } else if (opcion == L"--mbps-servidor") {
        const std::optional<std::uint64_t> n = numero(valor, 1, 1000);
        if (!n) {
          return LineaDeComandos{};
        }
        const std::uint64_t n_valor = *n;
        linea.opciones.bytes_por_segundo_servidor = static_cast<std::uint32_t>(n_valor * 125000);
        linea.opciones.bytes_por_segundo_otras = static_cast<std::uint32_t>(n_valor * 125000 / 4);
      } else if (opcion == L"--mbps-total") {
        const std::optional<std::uint64_t> n = numero(valor, 1, 10000);
        if (!n) {
          return LineaDeComandos{};
        }
        linea.opciones.bytes_por_segundo_total = *n * 125000;
      } else if (opcion == L"--cuota-gb") {
        const std::optional<std::uint64_t> n = numero(valor, 1, 100000);
        if (!n) {
          return LineaDeComandos{};
        }
        const std::uint64_t n_valor = *n;
        linea.opciones.cuota_diaria_servidor = n_valor << 30;
        linea.opciones.cuota_diaria_ip = (n_valor * 2) << 30;
      } else {
        return LineaDeComandos{};
      }
    }
  }

  return linea;
}

}

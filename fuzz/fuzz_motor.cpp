#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include <windows.h>

#include <gsl/gsl>

#include "client/motor_de_archivos.h"
#include "common/archivos.h"
#include "common/protocol/bytes.h"
#include "common/protocol/transferencias.h"

namespace {
namespace protocolo = ventrik::protocolo;
namespace cliente = ventrik::cliente;
using protocolo::kBytesPedazo;

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

const std::wstring& carpeta() {
  static const std::wstring ruta = [] {
    wchar_t base[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, base);
    std::wstring valor = std::wstring(base) + L"ventrik_fuzz_motor_" + std::to_wstring(GetCurrentProcessId());
    ventrik::crear_carpetas(valor);
    return valor;
  }();
  return ruta;
}

void vaciar(const std::wstring& lugar) {
  WIN32_FIND_DATAW datos = {};
  const HANDLE busqueda = FindFirstFileW((lugar + L"\\*").c_str(), &datos);
  if (busqueda == INVALID_HANDLE_VALUE) {
    return;
  }
  do {
    if ((datos.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
      DeleteFileW((lugar + L"\\" + datos.cFileName).c_str());
    }
  } while (FindNextFileW(busqueda, &datos) != FALSE);
  FindClose(busqueda);
}

void escribir_subida(const std::wstring& ruta, std::size_t largo) {
  const HANDLE archivo = CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (archivo == INVALID_HANDLE_VALUE) {
    return;
  }
  std::vector<std::uint8_t> datos(largo);
  for (std::size_t i = 0; i < largo; ++i) {
    datos[i] = static_cast<std::uint8_t>(i % 251);
  }
  DWORD escritos = 0;
  WriteFile(archivo, datos.data(), static_cast<DWORD>(datos.size()), &escritos, nullptr);
  CloseHandle(archivo);
}

protocolo::HuellaArchivo huella_de(std::uint64_t tamano) {
  std::vector<std::uint8_t> datos(static_cast<std::size_t>(tamano));
  for (std::size_t i = 0; i < datos.size(); ++i) {
    datos[i] = static_cast<std::uint8_t>(i % 7);
  }
  ventrik::SumaSha256 suma;
  suma.sumar(datos);
  return suma.terminar();
}

protocolo::Marco marco_al_azar(protocolo::Lector& lector, std::uint8_t que, std::uint32_t pedido, std::uint16_t n,
                               const protocolo::Adjunto& adjunto) {
  protocolo::Escritor e;
  std::uint16_t tipo = 0;
  switch (que % 6) {
    case 0: {
      const std::size_t cantidad = n % 64u;
      const auto bytes = lector.restante() >= cantidad ? lector.leer_bytes(cantidad) : gsl::span<const std::uint8_t>();
      return protocolo::Marco{static_cast<std::uint16_t>(80 + n % 16), std::vector<std::uint8_t>(bytes.begin(), bytes.end())};
    }
    case 1: {
      tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::pedazo);
      e.escribir_u32(pedido);
      const std::uint64_t desde = static_cast<std::uint64_t>(n % 4) * kBytesPedazo;
      e.escribir_u64(desde);
      const std::size_t largo = std::min<std::size_t>(
          n % 3 == 0 ? kBytesPedazo : n % 3 == 1 ? static_cast<std::size_t>(n % 1000) : kBytesPedazo + 1, 65535);
      e.escribir_u16(static_cast<std::uint16_t>(largo));
      std::vector<std::uint8_t> bytes(largo);
      for (std::size_t i = 0; i < largo; ++i) {
        bytes[i] = static_cast<std::uint8_t>((desde + i) % 7);
      }
      e.escribir_bytes(bytes);
      break;
    }
    case 2: {
      tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::bajada_aceptada);
      e.escribir_u32(pedido);
      e.escribir_u64(n % 2 == 0 ? adjunto.tamano : n);
      e.escribir_bytes(n % 3 != 0 ? adjunto.huella : protocolo::HuellaArchivo{});
      e.escribir_u64(n % 5 == 0 ? kBytesPedazo : 0);
      break;
    }
    case 3: {
      tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::subida_aceptada);
      e.escribir_u32(pedido);
      e.escribir_bytes(std::vector<std::uint8_t>(16, static_cast<std::uint8_t>(n)));
      e.escribir_u64(static_cast<std::uint64_t>(n % 4) * kBytesPedazo + (n % 7 == 0 ? 1 : 0));
      break;
    }
    case 4: {
      tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::recibido_hasta);
      e.escribir_u32(pedido);
      e.escribir_u64(static_cast<std::uint64_t>(n) * 97);
      break;
    }
    default: {
      tipo = static_cast<std::uint16_t>(n % 2 == 0 ? protocolo::TipoMensaje::terminada : protocolo::TipoMensaje::rechazada);
      e.escribir_u32(pedido);
      if (n % 2 == 0) {
        e.escribir_bytes(std::vector<std::uint8_t>(16, 4));
      } else {
        e.escribir_u8(static_cast<std::uint8_t>(1 + n % 21));
      }
      break;
    }
  }
  return protocolo::Marco{tipo, e.datos()};
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  protocolo::Lector lector(gsl::make_span(datos, largo));
  const std::wstring& lugar = carpeta();
  vaciar(lugar);
  const std::uint8_t primero = lector.leer_u8();
  cliente::OpcionesMotor opciones;
  opciones.carpeta = lugar;
  opciones.tamano_maximo = 3 * kBytesPedazo;
  opciones.espacio_libre = [primero](const std::wstring&) -> std::uint64_t {
    return (primero & 1) != 0 ? 0 : 100ull << 30;
  };
  opciones.marcar = [](const std::wstring&) { return true; };
  escribir_subida(lugar + L"\\subida.bin", 1 + static_cast<std::size_t>(lector.leer_u8()) * 700);
  protocolo::Adjunto adjunto{};
  adjunto.id.fill(3);
  const char* const nombres[] = {"foto.png", "CON.txt", "un.lnk", "notas.txt"};
  adjunto.nombre = nombres[lector.leer_u8() % 4];
  adjunto.tamano = 1 + lector.leer_u16() % (3 * kBytesPedazo);
  if ((primero & 2) != 0) {
    adjunto.huella = huella_de(adjunto.tamano);
  } else {
    adjunto.huella.fill(9);
  }
  adjunto.marca = 3;
  {
    cliente::MotorDeArchivos motor(opciones);
    const auto subida = motor.subir({lugar + L"\\subida.bin", 1, "subida.bin", false, std::nullopt, std::nullopt});
    const auto bajada = motor.bajar({adjunto, 1, std::wstring()});
    motor.bajar_base(static_cast<protocolo::BaseDeVirus>(lector.leer_u8() % 3), 0);
    for (int i = 0; i < 4; ++i) {
      if (const auto id = motor.por_preparar()) {
        motor.preparar(*id, [] { return true; });
      }
    }
    motor.conectada(lector.leer_u8());
    while (lector.ok() && lector.restante() >= 4) {
      const std::uint8_t que = lector.leer_u8();
      const std::uint32_t pedido = 1 + lector.leer_u8() % 6u;
      const std::uint16_t n = lector.leer_u16();
      if (que % 8 < 6) {
        if (!motor.recibir(marco_al_azar(lector, que, pedido, n, adjunto))) {
          motor.desconectada();
          motor.conectada(8);
        }
      } else if (que % 8 == 6) {
        protocolo::EstadoDeArchivo estado;
        estado.archivo.fill(4);
        estado.canal = 1;
        estado.estado = static_cast<std::uint8_t>(n);
        motor.estado_del_servidor(estado);
        if (n % 5 == 0) {
          motor.cancelar(n % 2 == 0 ? subida : bajada);
        }
      } else {
        motor.desconectada();
        motor.conectada(static_cast<std::uint8_t>(n));
      }
      std::vector<std::uint8_t> salida;
      ventrik::velocidad::Cubo bajar;
      ventrik::velocidad::Cubo subir;
      motor.producir(salida, bajar, subir);
      exigir(salida.size() <= 4u * 1024 * 1024);
      const auto vistas = motor.vistas();
      exigir(vistas.size() <= cliente::kMaximoTransferencias);
      for (const auto& vista : vistas) {
        exigir(vista.hecho <= std::max<std::uint64_t>(vista.tamano, 3 * kBytesPedazo));
      }
    }
  }
  vaciar(lugar);
  return 0;
}

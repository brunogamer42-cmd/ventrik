#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/inicio.h"
#include "common/cifrado/tls.h"
#include "common/protocol/relay.h"
#include "server/voz.h"

using namespace std::chrono_literals;
using ventrik::red::Direccion;

namespace {
void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

std::unique_ptr<ventrik::cifrado::Inicio> cifrado;

bool derivar(gsl::span<const std::uint8_t> identidad, gsl::span<std::uint8_t> clave) {
  for (std::size_t i = 0; i < clave.size(); ++i) {
    clave[i] = identidad[i % identidad.size()];
  }
  return true;
}
using Datagramas = std::vector<std::pair<Direccion, std::vector<std::uint8_t>>>;
}

extern "C" int LLVMFuzzerInitialize(int*, char***) {
  cifrado = std::make_unique<ventrik::cifrado::Inicio>();
  exigir(cifrado->ok());
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  auto entrada = gsl::make_span(datos, largo);
  if (entrada.empty()) {
    return 0;
  }
  auto ahora = ventrik::servidor::Instante{} + 1000s;
  Datagramas al_programa;
  Datagramas al_servidor;
  ventrik::servidor::Voz voz({}, [&](const Direccion& a, gsl::span<const std::uint8_t> d) {
    al_programa.emplace_back(a, std::vector<std::uint8_t>(d.begin(), d.end()));
  });
  exigir(voz.ok());
  const auto clave = voz.alta(1, 1, ahora, derivar);
  exigir(clave && voz.alta(2, 1, ahora, derivar) && voz.alta(3, 2, ahora, derivar));
  std::array<std::uint64_t, 3> numeros = {voz.numero_de(1), voz.numero_de(2), voz.numero_de(3)};
  exigir(numeros[0] == clave->numero && numeros[0] != ventrik::protocolo::kSinNumero);
  std::array<std::uint8_t, 32> secreto{};
  derivar(clave->identidad, secreto);
  const bool cifrar = (entrada[0] & 1) != 0;
  entrada = entrada.subspan(1);

  Direccion propia{0x0A000001, 5000};
  auto config = ventrik::cifrado::ConfigTls::para_voz_programa(clave->identidad, secreto);
  exigir(config != nullptr);
  std::vector<std::uint8_t> con_numero;
  const ventrik::cifrado::EnviarDatagrama enviar = [&](const Direccion&, gsl::span<const std::uint8_t> d) {
    if (ventrik::protocolo::poner_numero(clave->numero, d, con_numero)) {
      al_servidor.emplace_back(propia, con_numero);
    }
  };
  ventrik::cifrado::SesionTls programa(*config, enviar, Direccion{});
  bool listo = false;
  for (int vuelta = 0; cifrar && !listo && vuelta < 10; ++vuelta) {
    listo = programa.apreton() == ventrik::cifrado::Paso::listo;
    for (auto& [origen, d] : std::exchange(al_servidor, {})) {
      voz.recibir(origen, d, ahora);
    }
    for (auto& [destino, d] : std::exchange(al_programa, {})) {
      const auto separado = ventrik::protocolo::separar_numero(d);
      exigir(destino == propia && separado && separado->numero == clave->numero);
      programa.entregar(separado->resto);
      listo = listo || programa.apreton() == ventrik::cifrado::Paso::listo;
    }
  }
  exigir(!cifrar || (listo && voz.tiene_voz(1)));
  const auto inicio = ahora;
  bool dos_en_la_voz = true;
  std::vector<std::uint8_t> armado;

  while (entrada.size() >= 3) {
    if ((entrada[0] & 0x20) != 0) {
      const unsigned cual = (entrada[1] >> 1) % 3;
      voz.silencio((entrada[1] & 1u) != 0 ? 1u : 2u, static_cast<std::uint8_t>(cual == 2 ? 3 : cual));
    }
    if ((entrada[0] & 0x10) != 0) {
      voz.silenciados((entrada[1] & 1u) != 0 ? 1u : 2u,
                      (entrada[1] & 2u) != 0 ? std::vector<std::uint32_t>{1, 2} : std::vector<std::uint32_t>{});
    }
    if ((entrada[0] & 0x08) != 0) {
      ventrik::servidor::Susurros susurros{};
      auto& destino = susurros[entrada[1] % susurros.size()];
      destino.canal = (entrada[1] & 0x10) != 0 ? 1U + entrada[1] % 3U : 0U;
      if ((entrada[1] & 0x20) != 0) {
        destino.personas = {(entrada[1] & 0x40) != 0 ? 1U : 2U};
      }
      voz.susurros((entrada[1] & 1u) != 0 ? 1u : 2u, susurros);
    }
    if ((entrada[0] & 0x40) != 0 && (entrada[1] & 0x80) != 0) {
      dos_en_la_voz = !dos_en_la_voz;
      if (dos_en_la_voz) {
        const auto nueva = voz.alta(2, 1 + entrada[1] % 3u, ahora, derivar);
        exigir(nueva.has_value());
        numeros[1] = nueva->numero;
      } else {
        voz.baja(2);
        exigir(voz.numero_de(2) == ventrik::protocolo::kSinNumero);
      }
    }
    if ((entrada[0] & 0x04) != 0) {
      propia = Direccion{0x0A000010u | (entrada[1] & 3u), static_cast<std::uint16_t>(6000u + (entrada[1] >> 6))};
    }
    const std::size_t cuanto = std::min<std::size_t>(entrada[2] * 8u, entrada.size() - 3);
    auto trozo = entrada.subspan(3, cuanto);
    if ((entrada[2] & 1u) != 0 && ventrik::protocolo::poner_numero(numeros[entrada[1] % 3u], trozo, armado)) {
      trozo = armado;
    }
    if (cifrar && (entrada[0] & 0x80) != 0) {
      voz.recibir(propia, trozo, ahora);
    } else if (cifrar) {
      std::size_t escritos = 0;
      programa.escribir(entrada.subspan(3, cuanto), escritos);
      for (auto& [origen, d] : std::exchange(al_servidor, {})) {
        voz.recibir(origen, d, ahora);
      }
    } else {
      voz.recibir(Direccion{0x0A000000u | (entrada[0] & 3u), entrada[1]}, trozo, ahora);
    }
    for (const auto& salida : std::exchange(al_programa, {})) {
      const auto separado = ventrik::protocolo::separar_numero(salida.second);
      exigir(separado && std::find(numeros.begin(), numeros.end(), separado->numero) != numeros.end());
    }
    ahora += std::chrono::milliseconds(entrada[0]);
    voz.revisar(ahora);
    entrada = entrada.subspan(3 + cuanto);
    exigir(voz.pendientes() <= 64);
    exigir(!cifrar || ahora - inicio > 50s || voz.tiene_voz(1));
  }
  voz.revisar(ahora + 61s);
  exigir(!voz.tiene_voz(1) && !voz.tiene_voz(2));
  return 0;
}

#include <winsock2.h>
#include "relay/enchufes.h"
#include "common/cifrado/secreto.h"
#include <algorithm>
#include <climits>

namespace ventrik::relay {

Leido recibir_tcp(const red::Socket& cual, gsl::span<std::uint8_t> destino) {
  if (!cual.valido()) {
    return {Lectura::cerrado, 0};
  }
  if (destino.empty()) {
    return {Lectura::esperar, 0};
  }
  const int largo = static_cast<int>(std::min<std::size_t>(destino.size(), INT_MAX));
  const int n = recv(static_cast<SOCKET>(cual.get()), reinterpret_cast<char*>(destino.data()), largo, 0);
  if (n > 0) {
    return {Lectura::datos, static_cast<std::size_t>(n)};
  }
  if (n == 0) {
    return {Lectura::cerrado, 0};
  }
  if (WSAGetLastError() == WSAEWOULDBLOCK) {
    return {Lectura::esperar, 0};
  }
  return {Lectura::cerrado, 0};
}

std::optional<std::size_t> enviar_tcp(const red::Socket& cual, gsl::span<const std::uint8_t> datos) {
  if (!cual.valido()) {
    return std::nullopt;
  }
  if (datos.empty()) {
    return std::size_t{0};
  }
  const int largo = static_cast<int>(std::min<std::size_t>(datos.size(), INT_MAX));
  const int n = send(static_cast<SOCKET>(cual.get()), reinterpret_cast<const char*>(datos.data()), largo, 0);
  if (n >= 0) {
    return static_cast<std::size_t>(n);
  }
  if (WSAGetLastError() == WSAEWOULDBLOCK) {
    return std::size_t{0};
  }
  return std::nullopt;
}

std::optional<std::uint8_t> mirar_primer_byte(const red::Socket& cual, bool& cerrado) {
  cerrado = false;
  if (!cual.valido()) {
    cerrado = true;
    return std::nullopt;
  }
  char byte = 0;
  const int n = recv(static_cast<SOCKET>(cual.get()), reinterpret_cast<char*>(&byte), 1, MSG_PEEK);
  if (n == 1) {
    return static_cast<std::uint8_t>(static_cast<unsigned char>(byte));
  }
  if (n == 0) {
    cerrado = true;
    return std::nullopt;
  }
  if (WSAGetLastError() == WSAEWOULDBLOCK) {
    return std::nullopt;
  }
  cerrado = true;
  return std::nullopt;
}

JuntaDeSaludo::~JuntaDeSaludo() {
  cifrado::borrar(bytes_);
}

JuntaDeSaludo::Estado JuntaDeSaludo::juntar(const red::Socket& cual) {
  if (juntados_ == bytes_.size()) {
    return saludo().has_value() ? Estado::listo : Estado::malo;
  }
  if (!cual.valido()) {
    return Estado::malo;
  }
  const std::size_t faltan = bytes_.size() - juntados_;
  const int largo = static_cast<int>(std::min<std::size_t>(faltan, INT_MAX));
  const int n = recv(static_cast<SOCKET>(cual.get()), reinterpret_cast<char*>(bytes_.data() + juntados_), largo, 0);
  if (n == 0) {
    return Estado::malo;
  }
  if (n < 0) {
    if (WSAGetLastError() == WSAEWOULDBLOCK) {
      return Estado::falta;
    }
    return Estado::malo;
  }
  juntados_ += static_cast<std::size_t>(n);
  const protocolo::ClaseDeSaludo clase = protocolo::clase_de_saludo(bytes_[0]);
  if (clase == protocolo::ClaseDeSaludo::tls || clase == protocolo::ClaseDeSaludo::invalido) {
    return Estado::malo;
  }
  if (juntados_ < bytes_.size()) {
    return Estado::falta;
  }
  return saludo().has_value() ? Estado::listo : Estado::malo;
}

std::optional<protocolo::SaludoBinario> JuntaDeSaludo::saludo() const {
  if (juntados_ == bytes_.size()) {
    return protocolo::leer_saludo(bytes_);
  }
  return std::nullopt;
}

}

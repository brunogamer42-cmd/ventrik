#include "common/protocol/caminos.h"

#include <algorithm>

#include "common/cifrado/base32.h"
#include "common/cifrado/secreto.h"

namespace ventrik::protocolo {

static void borrar_texto(std::string& texto) {
  if (!texto.empty()) {
    cifrado::borrar(gsl::span<std::uint8_t>(reinterpret_cast<std::uint8_t*>(&texto[0]), texto.size()));
  }
}

static bool es_letra_del_alfabeto_mayuscula(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= '2' && c <= '7');
}

static bool es_letra_del_alfabeto(char c) {
  return es_letra_del_alfabeto_mayuscula(c) || (c >= 'a' && c <= 'z');
}

static char a_mayuscula(char c) {
  if (c >= 'a' && c <= 'z') {
    return static_cast<char>(c - 'a' + 'A');
  }
  return c;
}

static bool es_espacio_de_borde(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static std::string_view quitar_bordes(std::string_view texto) {
  std::size_t inicio = 0;
  std::size_t fin = texto.size();
  while (inicio < fin && es_espacio_de_borde(texto[inicio])) {
    ++inicio;
  }
  while (fin > inicio && es_espacio_de_borde(texto[fin - 1])) {
    --fin;
  }
  return texto.substr(inicio, fin - inicio);
}

static bool empieza_con(std::string_view texto, std::string_view prefijo) {
  if (texto.size() < prefijo.size()) {
    return false;
  }
  for (std::size_t i = 0; i < prefijo.size(); ++i) {
    char c = texto[i];
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
    if (c != prefijo[i]) {
      return false;
    }
  }
  return true;
}

static std::optional<std::vector<std::uint8_t>> decodificar(std::string_view datos) {
  std::string letras;
  letras.reserve(datos.size());
  for (char ch : datos) {
    if (ch >= 'a' && ch <= 'z') {
      letras.push_back(static_cast<char>(ch - 'a' + 'A'));
    } else {
      letras.push_back(ch);
    }
  }
  std::vector<std::uint8_t> bytes(letras.size() * 5 / 8);
  std::size_t letra = 0;
  std::size_t byte = 0;
  while (letra < letras.size()) {
    std::size_t cuantas = std::min<std::size_t>(8, letras.size() - letra);
    if (!cifrado::de_base32(std::string_view(letras).substr(letra, cuantas),
                            gsl::span<std::uint8_t>(bytes).subspan(byte, cuantas * 5 / 8))) {
      cifrado::borrar(bytes);
      borrar_texto(letras);
      return std::nullopt;
    }
    letra += 8;
    byte += 5;
  }
  std::string codificado = cifrado::a_base32(bytes, false);
  if (codificado != letras) {
    cifrado::borrar(bytes);
    borrar_texto(letras);
    borrar_texto(codificado);
    return std::nullopt;
  }
  borrar_texto(letras);
  borrar_texto(codificado);
  return std::optional<std::vector<std::uint8_t>>(std::move(bytes));
}

static bool camino_aceptable(const Camino& camino, const ReglasDeEnlace& reglas) {
  if (camino.direccion.puerto < 1024) {
    return false;
  }
  if (camino.tipo == TipoDeCamino::ipv4 || camino.tipo == TipoDeCamino::ipv6) {
    return es_direccion_aceptable(camino.direccion, reglas);
  }
  return true;
}

std::string codigo_a_texto(const CodigoCorto& codigo) {
  for (std::size_t i = 0; i < kLetrasCodigoCorto; ++i) {
    if (!es_letra_del_alfabeto_mayuscula(static_cast<char>(codigo[i]))) {
      return std::string();
    }
  }
  std::string texto;
  texto.reserve(kLetrasCodigoCorto + 1);
  for (std::size_t i = 0; i < kLetrasCodigoCorto; ++i) {
    texto.push_back(static_cast<char>(codigo[i]));
    if (i == 3) {
      texto.push_back('-');
    }
  }
  return texto;
}

std::optional<CodigoCorto> leer_codigo_corto(std::string_view texto) {
  texto = quitar_bordes(texto);
  if (texto.size() != 8 && texto.size() != 9) {
    return std::nullopt;
  }
  if (texto.size() == 9 && texto[4] != '-') {
    return std::nullopt;
  }
  CodigoCorto codigo{};
  std::size_t pos = 0;
  for (std::size_t i = 0; i < kLetrasCodigoCorto; ++i) {
    if (i == 4 && pos < texto.size() && texto[pos] == '-') {
      ++pos;
    }
    if (pos >= texto.size()) {
      return std::nullopt;
    }
    char c = texto[pos];
    if (!es_letra_del_alfabeto(c)) {
      return std::nullopt;
    }
    codigo[i] = static_cast<std::uint8_t>(a_mayuscula(c));
    ++pos;
  }
  if (pos != texto.size()) {
    return std::nullopt;
  }
  return codigo;
}

static std::optional<std::string> armar_invitacion(const EnlaceDeInvitacion& enlace, const Caminos& caminos) {
  std::vector<std::uint8_t> lugar;
  lugar.reserve(2048);
  Escritor escritor(std::move(lugar));
  escritor.escribir_u8(kVersionDeEnlace);
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(enlace.secreto.data(), enlace.secreto.size()));
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(enlace.huella.data(), enlace.huella.size()));
  escribir_caminos(escritor, caminos);
  if (!escritor.ok()) {
    std::vector<std::uint8_t> sobrantes = std::move(escritor).soltar();
    cifrado::borrar(sobrantes);
    return std::nullopt;
  }
  std::vector<std::uint8_t> bytes = std::move(escritor).soltar();
  constexpr std::size_t prefijo = 18;
  std::string datos = cifrado::a_base32(bytes, false);
  cifrado::borrar(bytes);
  std::string texto;
  texto.reserve(prefijo + datos.size());
  texto.append("ventrik://invitar/");
  texto.append(datos);
  borrar_texto(datos);
  if (texto.size() > kMaximoLargoDeEnlace) {
    borrar_texto(texto);
    return std::string();
  }
  return texto;
}

std::string armar_enlace(const EnlaceDeInvitacion& enlace) {
  if (enlace.caminos.directos.empty() && !enlace.caminos.relay.has_value()) {
    return std::string();
  }
  Caminos copia = enlace.caminos;
  while (true) {
    auto resultado = armar_invitacion(enlace, copia);
    if (!resultado.has_value()) {
      return std::string();
    }
    if (!resultado->empty()) {
      return std::move(*resultado);
    }
    if (copia.directos.empty()) {
      return std::string();
    }
    copia.directos.pop_back();
    if (copia.directos.empty() && !copia.relay.has_value()) {
      return std::string();
    }
  }
}

std::string armar_enlace(const EnlaceDeRelay& enlace) {
  Escritor escritor;
  escritor.escribir_u8(kVersionDeEnlace);
  escribir_camino(escritor, enlace.camino);
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(enlace.huella.data(), enlace.huella.size()));
  if (!escritor.ok()) {
    return std::string();
  }
  std::vector<std::uint8_t> bytes = std::move(escritor).soltar();
  std::string texto = std::string("ventrik://") + std::string("relay/") + cifrado::a_base32(bytes, false);
  cifrado::borrar(bytes);
  if (texto.size() > kMaximoLargoDeEnlace) {
    return std::string();
  }
  return texto;
}

std::string armar_enlace(const EnlaceCorto& enlace) {
  std::string texto_codigo = codigo_a_texto(enlace.codigo);
  if (texto_codigo.empty()) {
    return std::string();
  }
  std::string texto = std::string("ventrik://") + texto_codigo;
  if (texto.size() > kMaximoLargoDeEnlace) {
    return std::string();
  }
  return texto;
}

std::optional<Enlace> leer_enlace(std::string_view texto, const ReglasDeEnlace& reglas) {
  if (texto.size() > kMaximoLargoDeEnlace) {
    return std::nullopt;
  }

  texto = quitar_bordes(texto);
  for (char c : texto) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      return std::nullopt;
    }
  }

  if (!empieza_con(texto, "ventrik://")) {
    return std::nullopt;
  }

  std::string_view resto = texto.substr(10);
  if (!resto.empty() && resto.back() == '/') {
    resto = resto.substr(0, resto.size() - 1);
  }

  if (empieza_con(resto, "invitar/")) {
    std::string_view datos = resto.substr(8);
    auto bytes_opt = decodificar(datos);
    if (!bytes_opt) {
      return std::nullopt;
    }
    std::vector<std::uint8_t> bytes = std::move(*bytes_opt);
    Lector lector(bytes);
    if (lector.leer_u8() != kVersionDeEnlace) {
      cifrado::borrar(bytes);
      return std::nullopt;
    }

    EnlaceDeInvitacion invitacion;
    auto secreto_span = lector.leer_bytes(16);
    if (secreto_span.size() != 16) {
      cifrado::borrar(bytes);
      return std::nullopt;
    }
    std::copy(secreto_span.begin(), secreto_span.end(), invitacion.secreto.begin());
    auto huella_span = lector.leer_bytes(32);
    if (huella_span.size() != 32) {
      cifrado::borrar(bytes);
      return std::nullopt;
    }
    std::copy(huella_span.begin(), huella_span.end(), std::begin(invitacion.huella));
    leer_caminos(lector, invitacion.caminos);
    if (!lector.terminado()) {
      cifrado::borrar(bytes);
      return std::nullopt;
    }
    if (invitacion.caminos.directos.empty() && !invitacion.caminos.relay.has_value()) {
      cifrado::borrar(bytes);
      return std::nullopt;
    }
    for (const Camino& camino : invitacion.caminos.directos) {
      if (!camino_aceptable(camino, reglas)) {
        cifrado::borrar(bytes);
        return std::nullopt;
      }
    }
    if (invitacion.caminos.relay.has_value()) {
      if (!camino_aceptable(invitacion.caminos.relay->camino, reglas)) {
        cifrado::borrar(bytes);
        return std::nullopt;
      }
    }
    cifrado::borrar(bytes);
    return invitacion;
  }

  if (empieza_con(resto, "relay/")) {
    std::string_view datos = resto.substr(6);
    auto bytes_opt = decodificar(datos);
    if (!bytes_opt) {
      return std::nullopt;
    }
    std::vector<std::uint8_t> bytes = std::move(*bytes_opt);
    Lector lector(bytes);
    if (lector.leer_u8() != kVersionDeEnlace) {
      cifrado::borrar(bytes);
      return std::nullopt;
    }

    EnlaceDeRelay relay;
    leer_camino(lector, relay.camino);
    auto huella_span = lector.leer_bytes(32);
    if (huella_span.size() != 32) {
      cifrado::borrar(bytes);
      return std::nullopt;
    }
    std::copy(huella_span.begin(), huella_span.end(), std::begin(relay.huella));
    if (!lector.terminado()) {
      cifrado::borrar(bytes);
      return std::nullopt;
    }
    if (!camino_aceptable(relay.camino, reglas)) {
      cifrado::borrar(bytes);
      return std::nullopt;
    }
    cifrado::borrar(bytes);
    return relay;
  }

  auto codigo = leer_codigo_corto(resto);
  if (codigo) {
    return EnlaceCorto{*codigo};
  }
  return std::nullopt;
}

}

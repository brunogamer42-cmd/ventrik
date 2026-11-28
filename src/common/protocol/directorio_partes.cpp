#include "common/protocol/directorio_lista.h"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace ventrik::protocolo {

std::vector<DirectorioParteDeLista> partir_lista(std::uint64_t version,
                                                 const std::vector<FichaPublica>& fichas) {
  std::vector<DirectorioParteDeLista> resultado;
  if (version == 0 || fichas.size() > kMaximoFichas) {
    return resultado;
  }
  std::vector<std::size_t> tamanos;
  std::size_t bytes_totales = 0;
  for (const FichaPublica& ficha : fichas) {
    Escritor escritor;
    escribir_ficha_publica(escritor, ficha);
    if (!escritor.ok()) {
      return {};
    }
    const std::size_t bytes = escritor.datos().size();
    if (bytes > kMaximoBytesParte - 14 || bytes > kMaximoBytesDeLista - bytes_totales) {
      return {};
    }
    bytes_totales += bytes;
    tamanos.push_back(bytes);
  }
  if (fichas.empty()) {
    DirectorioParteDeLista parte;
    parte.version = version;
    parte.total = 1;
    resultado.push_back(std::move(parte));
    return resultado;
  }
  DirectorioParteDeLista actual;
  actual.version = version;
  std::size_t bytes_parte = 14;
  for (std::size_t i = 0; i < fichas.size(); ++i) {
    if (!actual.fichas.empty() && bytes_parte + tamanos[i] > kMaximoBytesParte) {
      resultado.push_back(std::move(actual));
      if (resultado.size() > kMaximoPartes) {
        return {};
      }
      actual = DirectorioParteDeLista{};
      actual.version = version;
      actual.parte = static_cast<std::uint16_t>(resultado.size());
      bytes_parte = 14;
    }
    if (bytes_parte + tamanos[i] > kMaximoBytesParte) {
      return {};
    }
    actual.fichas.push_back(fichas[i]);
    bytes_parte += tamanos[i];
  }
  resultado.push_back(std::move(actual));
  if (resultado.size() > kMaximoPartes) {
    return {};
  }
  const auto total = static_cast<std::uint16_t>(resultado.size());
  for (DirectorioParteDeLista& parte : resultado) {
    parte.total = total;
  }
  return resultado;
}

ArmadoDeLista::ArmadoDeLista(ReglasDeEnlace reglas) : reglas_(std::move(reglas)) {}

bool ArmadoDeLista::agregar(gsl::span<const std::uint8_t> cuerpo) {
  auto romper = [this]() {
    roto_ = true;
    fichas_.clear();
    huellas_.clear();
    return false;
  };
  if (roto_) {
    return false;
  }
  const std::size_t tamano = static_cast<std::size_t>(cuerpo.size());
  if (tamano < 14 || tamano > kMaximoBytesParte) {
    return romper();
  }
  const auto mensaje = leer_mensaje<DirectorioParteDeLista>(cuerpo);
  if (!mensaje) {
    return romper();
  }
  std::uint64_t version_candidata = version_;
  std::uint16_t total_candidata = total_;
  if (siguiente_ == 0) {
    version_candidata = mensaje->version;
    total_candidata = mensaje->total;
  } else if (mensaje->version != version_ || mensaje->total != total_) {
    return romper();
  }
  if (version_candidata == 0 || total_candidata == 0 ||
      static_cast<std::size_t>(total_candidata) > kMaximoPartes) {
    return romper();
  }
  if (mensaje->parte != siguiente_ || mensaje->parte >= total_candidata ||
      (mensaje->fichas.empty() && total_candidata != 1)) {
    return romper();
  }
  const std::size_t bytes_nuevos = tamano - 14;
  if (bytes_ > kMaximoBytesDeLista || bytes_nuevos > kMaximoBytesDeLista - bytes_ ||
      fichas_.size() > kMaximoFichas || mensaje->fichas.size() > kMaximoFichas - fichas_.size()) {
    return romper();
  }
  for (const FichaPublica& ficha : mensaje->fichas) {
    if (!es_ficha_publica_aceptable(ficha, reglas_) || !huellas_.insert(ficha.huella).second) {
      return romper();
    }
    fichas_.push_back(ficha);
  }
  bytes_ += bytes_nuevos;
  version_ = version_candidata;
  total_ = total_candidata;
  ++siguiente_;
  return true;
}

bool ArmadoDeLista::completa() const {
  return !roto_ && total_ != 0 && siguiente_ == total_;
}

std::uint64_t ArmadoDeLista::version() const {
  return version_;
}

std::vector<FichaPublica> ArmadoDeLista::soltar() {
  if (!completa()) {
    return {};
  }
  std::vector<FichaPublica> resultado = std::move(fichas_);
  fichas_.clear();
  huellas_.clear();
  version_ = 0;
  total_ = 0;
  siguiente_ = 0;
  bytes_ = 0;
  roto_ = false;
  return resultado;
}

}

#include "directory/libro.h"

#include "common/protocol/directorio_lista.h"
#include "common/protocol/pedidos.h"
#include <algorithm>
#include <memory>
#include <vector>

namespace ventrik::directorio {

std::shared_ptr<const Foto> Libro::foto(Instante ahora, std::uint64_t ms_de_pared) {
  if (foto_ && (!cambio_ || ahora - ultima_foto_ < opciones_.entre_fotos)) {
    return foto_;
  }

  std::vector<protocolo::FichaPublica> fichas_publicas;
  for (const auto& par : fichas_) {
    const Anotada& anotada = par.second;
    if (anotada.listada) {
      fichas_publicas.push_back(anotada.publica);
    }
  }

  const std::uint64_t anterior = foto_ ? foto_->version : 0;
  const std::uint64_t version = std::max(anterior + 1, ms_de_pared);

  const auto partes = protocolo::partir_lista(version, fichas_publicas);
  if (partes.empty()) {
    return foto_;
  }

  std::vector<std::vector<std::uint8_t>> marcos;
  std::size_t bytes = 0;
  for (const auto& parte : partes) {
    std::vector<std::uint8_t> marco;
    if (!protocolo::armar_mensaje(parte, marco)) {
      return foto_;
    }
    marcos.push_back(std::move(marco));
    bytes += marcos.back().size();
  }

  cambio_ = false;
  ultima_foto_ = ahora;
  foto_ = std::make_shared<const Foto>(Foto{version, std::move(marcos), bytes});
  return foto_;
}

}

#include "server/almacen.h"

#include <algorithm>
#include <utility>

#include "common/cifrado/boveda.h"
#include "common/cifrado/sobre.h"
#include "common/protocol/bytes.h"
#include "common/tipos_de_archivo.h"

namespace ventrik::servidor {

std::array<std::uint8_t, kBytesCabeceraAlmacen> armar_cabecera(const CabeceraAlmacen& cabecera) {
  protocolo::Escritor escritor;
  escritor.escribir_bytes(kMarcaAlmacen);
  escritor.escribir_u8(kVersionAlmacen);
  escritor.escribir_u8(static_cast<std::uint8_t>(cabecera.cifrado ? 1 : 0));
  escritor.escribir_u16(0);
  escritor.escribir_u64(cabecera.tamano);
  escritor.escribir_bytes(cabecera.id);
  const auto bytes = std::move(escritor).soltar();
  std::array<std::uint8_t, kBytesCabeceraAlmacen> resultado{};
  std::copy(bytes.begin(), bytes.end(), resultado.begin());
  return resultado;
}

std::optional<CabeceraAlmacen> leer_cabecera(gsl::span<const std::uint8_t> bytes) {
  if (bytes.size() != kBytesCabeceraAlmacen) {
    return std::nullopt;
  }
  protocolo::Lector lector(bytes);
  const auto marca = lector.leer_bytes(kMarcaAlmacen.size());
  const std::uint8_t version = lector.leer_u8();
  const std::uint8_t cifrado = lector.leer_u8();
  const std::uint16_t reservados = lector.leer_u16();
  const std::uint64_t tamano = lector.leer_u64();
  const auto id = lector.leer_bytes(protocolo::kBytesIdArchivo);
  if (!lector.terminado() || !std::equal(marca.begin(), marca.end(), kMarcaAlmacen.begin()) ||
      version != kVersionAlmacen || cifrado > 1 || reservados != 0 || tamano < 1 ||
      tamano > protocolo::kMaximoTamanoArchivo) {
    return std::nullopt;
  }
  CabeceraAlmacen cabecera;
  cabecera.cifrado = cifrado == 1;
  cabecera.tamano = tamano;
  std::copy(id.begin(), id.end(), cabecera.id.begin());
  return cabecera;
}

std::string a_hexa(const protocolo::IdArchivo& id) {
  static constexpr char kCifras[] = "0123456789abcdef";
  std::string resultado;
  resultado.reserve(id.size() * 2);
  for (const std::uint8_t byte : id) {
    resultado.push_back(kCifras[(byte >> 4) & 0x0F]);
    resultado.push_back(kCifras[byte & 0x0F]);
  }
  return resultado;
}

std::wstring nombre_con(const protocolo::IdArchivo& id, std::wstring_view extension) {
  const std::string hexa = a_hexa(id);
  std::wstring nombre(hexa.begin(), hexa.end());
  nombre.append(extension.begin(), extension.end());
  return nombre;
}

std::optional<protocolo::IdArchivo> id_con(std::wstring_view nombre, std::wstring_view extension) {
  if (nombre.size() != 2 * protocolo::kBytesIdArchivo + extension.size() ||
      nombre.substr(2 * protocolo::kBytesIdArchivo) != extension) {
    return std::nullopt;
  }
  const auto valor = [](wchar_t letra) -> int {
    return letra >= L'0' && letra <= L'9' ? letra - L'0' : letra >= L'a' && letra <= L'f' ? letra - L'a' + 10 : -1;
  };
  protocolo::IdArchivo id{};
  for (std::size_t i = 0; i < id.size(); ++i) {
    const int alto = valor(nombre[2 * i]);
    const int bajo = valor(nombre[2 * i + 1]);
    if (alto < 0 || bajo < 0) {
      return std::nullopt;
    }
    id[i] = static_cast<std::uint8_t>((alto << 4) | bajo);
  }
  return id;
}

std::wstring nombre_en_disco(const protocolo::IdArchivo& id) { return nombre_con(id, kExtensionAlmacen); }

std::optional<protocolo::IdArchivo> id_de_nombre(std::wstring_view nombre) {
  return id_con(nombre, kExtensionAlmacen);
}

std::uint64_t pedazos_de(std::uint64_t tamano) {
  return (tamano + protocolo::kBytesPedazo - 1) / protocolo::kBytesPedazo;
}

std::uint64_t largo_del_pedazo(std::uint64_t tamano, std::uint64_t numero) {
  const std::uint64_t total = pedazos_de(tamano);
  if (numero >= total) {
    return 0;
  }
  if (numero + 1 < total) {
    return protocolo::kBytesPedazo;
  }
  return tamano - numero * protocolo::kBytesPedazo;
}

std::uint64_t lugar_del_pedazo(bool cifrado, std::uint64_t numero) {
  return kBytesCabeceraAlmacen + numero * (protocolo::kBytesPedazo + (cifrado ? kBytesExtraPedazoCifrado : 0));
}

std::uint64_t pedazos_enteros_en_disco(bool cifrado, std::uint64_t tamano, std::uint64_t largo_en_disco) {
  const std::uint64_t extra = cifrado ? kBytesExtraPedazoCifrado : 0;
  const std::uint64_t total = pedazos_de(tamano);
  if (largo_en_disco <= kBytesCabeceraAlmacen) {
    return 0;
  }
  const std::uint64_t resto = largo_en_disco - kBytesCabeceraAlmacen;
  const std::uint64_t paso = protocolo::kBytesPedazo + extra;
  const std::uint64_t enteros = resto / paso;
  if (enteros >= total) {
    return total;
  }
  if (total > 0 && enteros == total - 1 && resto - enteros * paso >= largo_del_pedazo(tamano, total - 1) + extra) {
    return total;
  }
  return enteros;
}

std::optional<cifrado::Boveda> maestra_de_archivos(const cifrado::Boveda& boveda) {
  auto derivada = boveda.derivar(cifrado::kEtiquetaArchivos);
  if (!derivada) {
    return std::nullopt;
  }
  return cifrado::Boveda(std::move(*derivada));
}

std::optional<cifrado::Secreto> clave_de_archivo(const cifrado::Boveda& maestra, const protocolo::IdArchivo& id) {
  return maestra.derivar(a_hexa(id));
}

std::array<std::uint8_t, kBytesAsociadosPedazo> asociados_del_pedazo(const protocolo::IdArchivo& id,
                                                                      std::uint64_t numero, std::uint64_t tamano) {
  protocolo::Escritor escritor;
  escritor.escribir_bytes(id);
  escritor.escribir_u64(numero);
  escritor.escribir_u8(static_cast<std::uint8_t>(numero + 1 == pedazos_de(tamano) ? 1 : 0));
  escritor.escribir_u64(tamano);
  const auto bytes = std::move(escritor).soltar();
  std::array<std::uint8_t, kBytesAsociadosPedazo> resultado{};
  std::copy(bytes.begin(), bytes.end(), resultado.begin());
  return resultado;
}

std::optional<std::vector<std::uint8_t>> sellar_pedazo(const cifrado::Secreto& clave, const protocolo::IdArchivo& id,
                                                       std::uint64_t numero, std::uint64_t tamano,
                                                       gsl::span<const std::uint8_t> claro) {
  const std::uint64_t largo = largo_del_pedazo(tamano, numero);
  if (largo == 0 || claro.size() != largo) {
    return std::nullopt;
  }
  return cifrado::sellar(clave.bytes(), asociados_del_pedazo(id, numero, tamano), claro);
}

std::optional<cifrado::Secreto> abrir_pedazo(const cifrado::Secreto& clave, const protocolo::IdArchivo& id,
                                             std::uint64_t numero, std::uint64_t tamano,
                                             gsl::span<const std::uint8_t> sellado) {
  const std::uint64_t largo = largo_del_pedazo(tamano, numero);
  if (largo == 0 || sellado.size() != largo + kBytesExtraPedazoCifrado) {
    return std::nullopt;
  }
  auto abierto = cifrado::abrir_sellado(clave.bytes(), asociados_del_pedazo(id, numero, tamano), sellado);
  if (!abierto || abierto->size() != largo) {
    return std::nullopt;
  }
  return abierto;
}

std::vector<std::uint8_t> armar_datos(const DatosDelArchivo& datos) {
  protocolo::Escritor escritor;
  escritor.escribir_texto(datos.nombre, protocolo::kMaximoBytesNombreArchivo);
  escritor.escribir_u8(static_cast<std::uint8_t>(datos.tipo));
  escritor.escribir_bytes(datos.huella);
  if (datos.con_contrasena) {
    escritor.escribir_u8(1);
  }
  return std::move(escritor).soltar();
}

std::optional<DatosDelArchivo> leer_datos(gsl::span<const std::uint8_t> bytes) {
  protocolo::Lector lector(bytes);
  DatosDelArchivo datos;
  datos.nombre = lector.leer_texto(protocolo::kMaximoBytesNombreArchivo);
  const std::uint8_t tipo = lector.leer_u8();
  const auto huella = lector.leer_bytes(protocolo::kBytesHuellaArchivo);
  if (!lector.terminado()) {
    if (lector.leer_u8() != 1) {
      return std::nullopt;
    }
    datos.con_contrasena = true;
  }
  if (!lector.terminado() || tipo > static_cast<std::uint8_t>(protocolo::kUltimoTipoArchivo) ||
      !tipos::es_nombre_de_archivo_valido(datos.nombre)) {
    return std::nullopt;
  }
  datos.tipo = static_cast<protocolo::TipoArchivo>(tipo);
  std::copy(huella.begin(), huella.end(), datos.huella.begin());
  return datos;
}

std::optional<std::vector<std::uint8_t>> sellar_datos(const cifrado::Secreto& clave, const protocolo::IdArchivo& id,
                                                      const DatosDelArchivo& datos) {
  return cifrado::sellar(clave.bytes(), id, armar_datos(datos));
}

std::optional<DatosDelArchivo> abrir_datos(const cifrado::Secreto& clave, const protocolo::IdArchivo& id,
                                           gsl::span<const std::uint8_t> sellados) {
  const auto abierto = cifrado::abrir_sellado(clave.bytes(), id, sellados);
  if (!abierto) {
    return std::nullopt;
  }
  return leer_datos(abierto->bytes());
}

}

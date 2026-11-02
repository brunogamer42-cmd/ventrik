#include "client/comprimidos.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "common/utf.h"

namespace ventrik::cliente {
namespace {

bool es_byte_valido(std::uint8_t byte) {
  return byte >= 0x20 && byte != 0x7F;
}

bool es_clave_valida(std::string_view clave) {
  if (clave.empty() || clave.size() > 48) { return false; }
  if (clave.front() == ' ' || clave.back() == ' ') { return false; }
  for (char c : clave) {
    std::uint8_t b = static_cast<std::uint8_t>(c);
    if ((b >= 'a' && b <= 'z') ||
        (b >= 'A' && b <= 'Z') ||
        (b >= '0' && b <= '9') ||
        b == ' ' ||
        b == '-' ||
        b == '(' ||
        b == ')' ||
        b == '.' ||
        b == '/' ||
        b == '_' ) {
      continue;
    }
    return false;
  }
  return true;
}

std::string a_minusculas_ascii(std::string_view texto) {
  std::string res;
  res.reserve(texto.size());
  for (char c : texto) {
    std::uint8_t b = static_cast<std::uint8_t>(c);
    if (b >= 'A' && b <= 'Z') {
      res.push_back(static_cast<char>(b + 32));
    } else {
      res.push_back(c);
    }
  }
  return res;
}

bool es_ruta_valida(std::string_view ruta) {
  if (ruta.empty()) { return false; }
  if (ruta.size() > kMaximoBytesRutaComprimido) { return false; }
  if (!ventrik::es_utf8_valido(ruta)) { return false; }
  if (ruta.front() == '\\') { return false; }
  for (char c : ruta) {
    if (c == ':' || c == '/' || c == '<' || c == '>' ||
        c == '"' || c == '|' || c == '?' || c == '*') {
      return false;
    }
  }
  std::size_t componentes = 0;
  std::size_t i = 0;
  while (i <= ruta.size()) {
    std::size_t j = i;
    while (j < ruta.size() && ruta[j] != '\\') {
      ++j;
    }
    std::string_view comp = ruta.substr(i, j - i);
    if (comp.empty()) { return false; }
    if (comp == "." || comp == "..") { return false; }
    char ultimo = comp.back();
    if (ultimo == '.' || ultimo == ' ') { return false; }
    std::size_t pos_punto = comp.find('.');
    std::string_view base = (pos_punto == std::string_view::npos) ? comp : comp.substr(0, pos_punto);
    if (!base.empty()) {
      std::string base_min = a_minusculas_ascii(base);
      static const char* prohibidos[] = {
        "con","prn","aux","nul",
        "com1","com2","com3","com4","com5","com6","com7","com8","com9",
        "lpt1","lpt2","lpt3","lpt4","lpt5","lpt6","lpt7","lpt8","lpt9"
      };
      for (const char* p : prohibidos) {
        if (base_min == p) { return false; }
      }
    }
    ++componentes;
    if (componentes > kMaximoProfundidadComprimido) { return false; }
    if (j == ruta.size()) { break; }
    i = j + 1;
  }
  return true;
}

bool es_numero_decimal_valido(std::string_view txt, std::uint64_t& valor) {
  if (txt.empty() || txt.size() > 20) { return false; }
  std::uint64_t acc = 0;
  for (char c : txt) {
    if (c < '0' || c > '9') { return false; }
    std::uint64_t d = static_cast<std::uint64_t>(c - '0');
    if (acc > (UINT64_MAX - d) / 10) { return false; }
    acc = acc * 10 + d;
  }
  valor = acc;
  return true;
}

}

bool es_contrasena_valida(std::string_view contrasena) {
  if (contrasena.empty()) { return false; }
  if (contrasena.size() > kMaximoBytesContrasenaComprimido) { return false; }
  if (!ventrik::es_utf8_valido(contrasena)) { return false; }
  const std::uint8_t* datos = reinterpret_cast<const std::uint8_t*>(contrasena.data());
  for (std::size_t i = 0; i < contrasena.size(); ++i) {
    std::uint8_t b = datos[i];
    if (b < 0x20 || b == 0x7F) { return false; }
    if (b == 0xC2 && i + 1 < contrasena.size()) {
      std::uint8_t nxt = datos[i + 1];
      if (nxt >= 0x80 && nxt <= 0x9F) { return false; }
    }
  }
  return true;
}

bool pide_contrasena_segun_la_lista(const antivirus::ResultadoDeCaja& lista) {
  if (lista.fin != antivirus::FinDeCaja::termino) {
    return false;
  }
  if (lista.errores.find("Wrong password") != std::string::npos) {
    return true;
  }
  if (lista.codigo != 0) {
    return lista.salida.find("Enter password") != std::string::npos;
  }
  const auto leida = leer_lista_de_7zip(lista.salida);
  return leida.has_value() && leida->cifrado;
}

std::optional<ListaDe7zip> leer_lista_de_7zip(std::string_view salida) {
  if (salida.size() > kMaximoSalidaDe7zip) { return std::nullopt; }

  std::vector<std::string_view> lineas;
  std::size_t inicio = 0;
  while (inicio < salida.size()) {
    std::size_t pos = salida.find('\n', inicio);
    std::size_t fin = (pos == std::string_view::npos) ? salida.size() : pos;
    std::size_t largo = fin - inicio;
    if (largo > 0 && salida[fin - 1] == '\r') {
      largo--;
    }
    std::string_view linea = salida.substr(inicio, largo);
    if (linea.size() > kMaximoLineaDe7zip) { return std::nullopt; }
    for (char c : linea) {
      if (!es_byte_valido(static_cast<std::uint8_t>(c))) { return std::nullopt; }
    }
    lineas.push_back(linea);
    if (pos == std::string_view::npos) { break; }
    inicio = pos + 1;
  }

  std::size_t idx_dash = std::string_view::npos;
  std::size_t idx_sep = std::string_view::npos;
  std::size_t cuenta_dash = 0;
  std::size_t cuenta_sep = 0;
  std::size_t cuenta_enter = 0;
  for (std::size_t i = 0; i < lineas.size(); ++i) {
    if (lineas[i] == "--") {
      ++cuenta_dash;
      if (idx_dash == std::string_view::npos) { idx_dash = i; }
    } else if (lineas[i] == "----------") {
      ++cuenta_sep;
      if (idx_sep == std::string_view::npos) { idx_sep = i; }
    } else if (lineas[i].rfind("Enter password", 0) == 0) {
      ++cuenta_enter;
    }
  }
  if (cuenta_dash != 1 || cuenta_sep != 1) { return std::nullopt; }
  if (idx_sep <= idx_dash) { return std::nullopt; }
  if (cuenta_enter > 1) { return std::nullopt; }

  for (std::size_t i = idx_dash + 1; i < idx_sep; ++i) {
    if (lineas[i] == "Multivolume = +") { return std::nullopt; }
    if (lineas[i].rfind("Volumes = ", 0) == 0) {
      std::string_view val = lineas[i].substr(std::string_view("Volumes = ").size());
      if (val != "1") { return std::nullopt; }
    }
  }

  std::vector<std::vector<std::pair<std::string, std::string>>> bloques;
  std::size_t i = idx_sep + 1;
  while (i < lineas.size()) {
    while (i < lineas.size() && lineas[i].empty()) { ++i; }
    if (i >= lineas.size()) { break; }
    std::vector<std::pair<std::string, std::string>> entradas;
    while (i < lineas.size() && !lineas[i].empty()) {
      std::string_view l = lineas[i];
      std::size_t pos_eq = l.find(" = ");
      if (pos_eq == std::string_view::npos) { return std::nullopt; }
      std::string_view clave_sv = l.substr(0, pos_eq);
      std::string_view valor_sv = l.substr(pos_eq + 3);
      if (!es_clave_valida(clave_sv)) { return std::nullopt; }
      std::string clave(clave_sv);
      std::string valor(valor_sv);
      entradas.emplace_back(std::move(clave), std::move(valor));
      ++i;
    }
    bloques.push_back(std::move(entradas));
  }
  if (bloques.size() > kMaximoEntradasComprimido) { return std::nullopt; }

  if (!bloques.empty()) {
    const auto& primera = bloques.front();
    if (primera.empty() || primera.front().first != "Path") { return std::nullopt; }
    std::vector<std::string> secuencia;
    std::set<std::string> uniq;
    for (const auto& p : primera) {
      if (!uniq.insert(p.first).second) { return std::nullopt; }
      secuencia.push_back(p.first);
    }
    for (const auto& b : bloques) {
      if (b.size() != secuencia.size()) { return std::nullopt; }
      for (std::size_t k = 0; k < b.size(); ++k) {
        if (b[k].first != secuencia[k]) { return std::nullopt; }
      }
    }
  }

  ListaDe7zip lista;
  std::set<std::string> rutas_minus;
  for (const auto& bloque : bloques) {
    std::string ruta;
    bool es_carpeta = false;
    bool es_enlace = false;
    bool es_cifrada = false;
    bool size_present = false;
    std::string size_str;
    std::uint64_t tam = 0;

    for (const auto& kv : bloque) {
      const std::string& clave = kv.first;
      const std::string& valor = kv.second;
      if (clave == "Path") {
        ruta = valor;
      } else if (clave == "Folder") {
        if (valor == "+") { es_carpeta = true; }
      } else if (clave == "Attributes") {
        std::size_t sp = valor.find(' ');
        std::string_view token = (sp == std::string_view::npos) ? std::string_view(valor) : std::string_view(valor).substr(0, sp);
        if (token.find('D') != std::string_view::npos) { es_carpeta = true; }
        if (token.find('L') != std::string_view::npos) { es_enlace = true; }
        if (sp != std::string_view::npos) {
          std::string_view resto = std::string_view(valor).substr(sp + 1);
          if (!resto.empty() && resto[0] == 'l') { es_enlace = true; }
        }
      } else if (clave == "Encrypted") {
        if (valor == "+") { es_cifrada = true; }
      } else if (clave == "Size") {
        size_present = true;
        size_str = valor;
      } else if (clave == "Alternate Stream") {
        if (valor == "+") { return std::nullopt; }
      } else if (clave == "Anti") {
        if (valor == "+") { return std::nullopt; }
      } else if (clave == "Deleted") {
        if (valor == "+") { return std::nullopt; }
      } else if (clave == "Error") {
        if (!valor.empty()) { return std::nullopt; }
      } else if (clave == "Symbolic Link" || clave == "Hard Link" ||
                 clave == "Link" || clave == "Copy Link") {
        if (!valor.empty()) { es_enlace = true; }
      }
    }

    if (!es_ruta_valida(ruta)) { return std::nullopt; }
    std::string ruta_min = a_minusculas_ascii(ruta);
    if (!rutas_minus.insert(ruta_min).second) { return std::nullopt; }

    if (!es_carpeta) {
      if (!size_present) { return std::nullopt; }
      if (!es_numero_decimal_valido(size_str, tam)) { return std::nullopt; }
    }

    if (es_cifrada) { lista.cifrado = true; }
    if (es_enlace) { lista.enlaces = true; }
    if (es_carpeta) {
      EntradaDeLista ent;
      ent.ruta = std::move(ruta);
      ent.tamano = 0;
      ent.carpeta = true;
      ent.cifrada = es_cifrada;
      lista.entradas.push_back(std::move(ent));
    } else {
      EntradaDeLista ent;
      ent.ruta = std::move(ruta);
      ent.tamano = tam;
      ent.carpeta = false;
      ent.cifrada = es_cifrada;
      lista.entradas.push_back(std::move(ent));
      ++lista.archivos;
      if (lista.bytes > UINT64_MAX - tam) {
        lista.bytes = UINT64_MAX;
      } else {
        lista.bytes += tam;
      }
    }
  }

  {
    std::set<std::string> archivos_minus;
    for (const auto& ent : lista.entradas) {
      if (!ent.carpeta) {
        archivos_minus.insert(a_minusculas_ascii(ent.ruta));
      }
    }
    for (const auto& ent : lista.entradas) {
      std::size_t pos = 0;
      while (true) {
        std::size_t nxt = ent.ruta.find('\\', pos);
        if (nxt == std::string_view::npos) { break; }
        std::string_view pref = std::string_view(ent.ruta).substr(0, nxt);
        std::string pref_min = a_minusculas_ascii(pref);
        if (archivos_minus.find(pref_min) != archivos_minus.end()) {
          return std::nullopt;
        }
        pos = nxt + 1;
      }
    }
  }

  return lista;
}

}

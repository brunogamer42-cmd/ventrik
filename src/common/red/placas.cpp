#include "common/red/red.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "common/utf.h"

namespace ventrik::red {

namespace {

bool contiene(const wchar_t* texto, std::wstring_view buscado) {
  if (texto == nullptr) {
    return false;
  }
  std::wstring minusculas(texto);
  for (auto& c : minusculas) {
    if (c >= L'A' && c <= L'Z') {
      c = static_cast<wchar_t>(c - L'A' + L'a');
    }
  }
  return minusculas.find(buscado) != std::wstring::npos;
}

bool leer_ip(const SOCKET_ADDRESS& origen, Direccion& ip) {
  const sockaddr* sa = origen.lpSockaddr;
  if (sa == nullptr) {
    return false;
  }
  ip.puerto = 0;
  if (sa->sa_family == AF_INET) {
    if (origen.iSockaddrLength < static_cast<int>(sizeof(sockaddr_in))) {
      return false;
    }
    const auto* sin = reinterpret_cast<const sockaddr_in*>(sa);
    const auto* p = reinterpret_cast<const std::uint8_t*>(&sin->sin_addr);
    std::array<std::uint8_t, 4> b{};
    std::copy(p, p + 4, b.begin());
    ip.familia = Familia::ipv4;
    ip.ipv4 = (std::uint32_t{b[0]} << 24) | (std::uint32_t{b[1]} << 16) | (std::uint32_t{b[2]} << 8) |
              std::uint32_t{b[3]};
    return true;
  }
  if (sa->sa_family == AF_INET6) {
    if (origen.iSockaddrLength < static_cast<int>(sizeof(sockaddr_in6))) {
      return false;
    }
    const auto* sin6 = reinterpret_cast<const sockaddr_in6*>(sa);
    const auto* p = reinterpret_cast<const std::uint8_t*>(&sin6->sin6_addr);
    ip.familia = Familia::ipv6;
    std::copy(p, p + 16, ip.ipv6.begin());
    ip.zona = sin6->sin6_scope_id;
    return true;
  }
  return false;
}

std::uint8_t prefijo_de(const IP_ADAPTER_PREFIX* primero, const Direccion& ip) {
  const ULONG maximo = ip.familia == Familia::ipv4 ? 32 : 128;
  bool hallado = false;
  ULONG mejor = maximo;
  for (const IP_ADAPTER_PREFIX* p = primero; p != nullptr; p = p->Next) {
    Direccion red;
    if (!leer_ip(p->Address, red) || red.familia != ip.familia || p->PrefixLength >= maximo) {
      continue;
    }
    if ((hallado && p->PrefixLength <= mejor) ||
        !en_la_subred(ip, Subred{red, static_cast<std::uint8_t>(p->PrefixLength)})) {
      continue;
    }
    hallado = true;
    mejor = p->PrefixLength;
  }
  return static_cast<std::uint8_t>(mejor);
}

}

std::vector<Placa> placas() {
  std::vector<std::uint64_t> lugar(16384 / sizeof(std::uint64_t));
  ULONG tamano = static_cast<ULONG>(lugar.size() * sizeof(std::uint64_t));
  ULONG resultado = ERROR_BUFFER_OVERFLOW;
  for (int intento = 0; intento < 3 && resultado == ERROR_BUFFER_OVERFLOW; ++intento) {
    resultado = GetAdaptersAddresses(AF_UNSPEC,
                                     GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                                         GAA_FLAG_SKIP_DNS_SERVER,
                                     nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(lugar.data()), &tamano);
    if (resultado == ERROR_BUFFER_OVERFLOW) {
      lugar.resize((tamano + sizeof(std::uint64_t) - 1) / sizeof(std::uint64_t));
      tamano = static_cast<ULONG>(lugar.size() * sizeof(std::uint64_t));
    }
  }
  std::vector<Placa> lista;
  if (resultado != NO_ERROR) {
    return lista;
  }
  DWORD de_salida = 0;
  const bool hay_salida = GetBestInterface(htonl(0x08080808u), &de_salida) == NO_ERROR;
  for (const auto* a = reinterpret_cast<const IP_ADAPTER_ADDRESSES*>(lugar.data()); a != nullptr && lista.size() < 32;
       a = a->Next) {
    if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK || a->IfType == IF_TYPE_TUNNEL ||
        a->AdapterName == nullptr) {
      continue;
    }
    Placa placa;
    placa.id = a->AdapterName;
    placa.de_salida = hay_salida && a->IfIndex == de_salida;
    if (placa.id.size() > 64) {
      continue;
    }
    if (a->FriendlyName != nullptr) {
      placa.nombre = a_utf8(std::wstring_view(a->FriendlyName));
      if (placa.nombre.size() > 64) {
        std::size_t fin = 64;
        while (fin > 0 && (static_cast<unsigned char>(placa.nombre[fin]) & 0xC0) == 0x80) {
          --fin;
        }
        placa.nombre.resize(fin);
      }
    }
    if (contiene(a->Description, L"zerotier") || contiene(a->FriendlyName, L"zerotier")) {
      placa.tipo = TipoDePlaca::zerotier;
    } else if (contiene(a->Description, L"tailscale") || contiene(a->FriendlyName, L"tailscale")) {
      placa.tipo = TipoDePlaca::tailscale;
    }
    for (const auto* u = a->FirstUnicastAddress; u != nullptr && placa.ips.size() < 16; u = u->Next) {
      IpDePlaca ip;
      Direccion& d = ip.red.direccion;
      if (!leer_ip(u->Address, d)) {
        continue;
      }
      ip.red.prefijo = prefijo_de(a->FirstPrefix, d);
      if (d.familia == Familia::ipv4) {
        ip.para_invitar = (d.ipv4 >> 16) != 0xA9FE;
      } else {
        ip.para_invitar = (u->Flags & IP_ADAPTER_ADDRESS_DNS_ELIGIBLE) != 0 &&
                          u->SuffixOrigin != IpSuffixOriginLinkLayerAddress && u->DadState == IpDadStatePreferred &&
                          !(d.ipv6[0] == 0xFE && (d.ipv6[1] & 0xC0) == 0x80);
      }
      placa.ips.push_back(ip);
    }
    if (!placa.ips.empty()) {
      lista.push_back(std::move(placa));
    }
  }
  return lista;
}

}

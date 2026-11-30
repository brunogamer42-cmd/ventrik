struct IUnknown;
#include "server/firewall.h"
#include <cwchar>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <windows.h>
#include <oleauto.h>
#include <netfw.h>
#include <shellapi.h>
#include "common/red/red.h"
#include "common/antivirus/caja.h"
#include "common/sin_administrador.h"

namespace ventrik::servidor {
namespace {
struct LiberarCom {
  void operator()(IUnknown* objeto) const { objeto->Release(); }
};
template <typename T>
using Com = std::unique_ptr<T, LiberarCom>;

struct LiberarTexto {
  void operator()(BSTR texto) const { SysFreeString(texto); }
};
using Texto = std::unique_ptr<OLECHAR, LiberarTexto>;

class ConCom {
 public:
  ConCom() : bien_(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {}
  ~ConCom() { if (bien_) { CoUninitialize(); } }
  ConCom(const ConCom&) = delete;
  ConCom& operator=(const ConCom&) = delete;
 private:
  bool bien_ = false;
};

template <typename T>
Com<T> crear(REFCLSID clase) {
  T* objeto = nullptr;
  if (FAILED(CoCreateInstance(clase, nullptr, CLSCTX_INPROC_SERVER, __uuidof(T), reinterpret_cast<void**>(&objeto)))) {
    return Com<T>();
  }
  return Com<T>(objeto);
}

Texto texto(const std::wstring& valor) { return Texto(SysAllocString(valor.c_str())); }

bool poner_moderna(INetFwPolicy2& politica, const std::vector<ReglaDeFirewall>& reglas, const std::wstring& programa) {
  INetFwRules* crudas = nullptr;
  if (FAILED(politica.get_Rules(&crudas)) || crudas == nullptr) { return false; }
  const Com<INetFwRules> lista(crudas);
  const Texto aplicacion = texto(programa);
  for (const auto& regla : reglas) {
    const Texto nombre = texto(regla.nombre);
    const Texto puertos = texto(std::to_wstring(regla.puerto));
    const Texto remotas = texto(regla.solo_red_local ? L"LocalSubnet" : L"*");
    if (!nombre || !puertos || !remotas) { return false; }
    const auto nueva = crear<INetFwRule>(__uuidof(NetFwRule));
    if (!nueva) { return false; }
    if (FAILED(nueva->put_Name(nombre.get())) || FAILED(nueva->put_ApplicationName(aplicacion.get())) ||
        FAILED(nueva->put_Protocol(regla.udp ? NET_FW_IP_PROTOCOL_UDP : NET_FW_IP_PROTOCOL_TCP)) ||
        FAILED(nueva->put_LocalPorts(puertos.get())) || FAILED(nueva->put_RemoteAddresses(remotas.get())) ||
        FAILED(nueva->put_Direction(NET_FW_RULE_DIR_IN)) || FAILED(nueva->put_Action(NET_FW_ACTION_ALLOW)) ||
        FAILED(nueva->put_Profiles(NET_FW_PROFILE2_DOMAIN | NET_FW_PROFILE2_PRIVATE |
                                   (regla.publicas ? NET_FW_PROFILE2_PUBLIC : 0))) ||
        FAILED(nueva->put_EdgeTraversal(VARIANT_FALSE)) || FAILED(nueva->put_Enabled(VARIANT_TRUE))) {
      return false;
    }
    lista->Remove(nombre.get());
    if (FAILED(lista->Add(nueva.get()))) { return false; }
  }
  return true;
}

bool poner_xp(INetFwMgr& gestor, const std::vector<ReglaDeFirewall>& reglas) {
  INetFwPolicy* cruda = nullptr;
  if (FAILED(gestor.get_LocalPolicy(&cruda)) || cruda == nullptr) { return false; }
  const Com<INetFwPolicy> politica(cruda);
  const NET_FW_PROFILE_TYPE perfiles[] = {NET_FW_PROFILE_DOMAIN, NET_FW_PROFILE_STANDARD};
  for (const auto perfil : perfiles) {
    INetFwProfile* perfil_crudo = nullptr;
    if (FAILED(politica->GetProfileByType(perfil, &perfil_crudo)) || perfil_crudo == nullptr) { return false; }
    const Com<INetFwProfile> perfil_com(perfil_crudo);
    INetFwOpenPorts* puertos_crudos = nullptr;
    if (FAILED(perfil_com->get_GloballyOpenPorts(&puertos_crudos)) || puertos_crudos == nullptr) { return false; }
    const Com<INetFwOpenPorts> puertos(puertos_crudos);
    for (const auto& regla : reglas) {
      const Texto nombre = texto(regla.nombre);
      if (!nombre) { return false; }
      const auto puerto = crear<INetFwOpenPort>(__uuidof(NetFwOpenPort));
      if (!puerto) { return false; }
      if (FAILED(puerto->put_Name(nombre.get())) || FAILED(puerto->put_Port(regla.puerto)) ||
          FAILED(puerto->put_Protocol(regla.udp ? NET_FW_IP_PROTOCOL_UDP : NET_FW_IP_PROTOCOL_TCP)) ||
          FAILED(puerto->put_Scope(regla.solo_red_local ? NET_FW_SCOPE_LOCAL_SUBNET : NET_FW_SCOPE_ALL)) ||
          FAILED(puerto->put_Enabled(VARIANT_TRUE)) || FAILED(puertos->Add(puerto.get()))) {
        return false;
      }
    }
  }
  return true;
}

bool igual(const Texto& valor, const std::wstring& esperado) {
  return valor && _wcsicmp(valor.get(), esperado.c_str()) == 0;
}

bool regla_moderna_bien(INetFwRules& lista, const ReglaDeFirewall& regla, const std::wstring& programa) {
  const Texto nombre = texto(regla.nombre);
  if (!nombre) { return false; }
  INetFwRule* cruda = nullptr;
  if (FAILED(lista.Item(nombre.get(), &cruda)) || cruda == nullptr) { return false; }
  const Com<INetFwRule> puesta(cruda);
  VARIANT_BOOL prendida = VARIANT_FALSE;
  NET_FW_ACTION accion = NET_FW_ACTION_BLOCK;
  NET_FW_RULE_DIRECTION direccion = NET_FW_RULE_DIR_IN;
  long protocolo = 0;
  long perfiles = 0;
  if (FAILED(puesta->get_Enabled(&prendida)) || FAILED(puesta->get_Action(&accion)) ||
      FAILED(puesta->get_Direction(&direccion)) || FAILED(puesta->get_Protocol(&protocolo)) ||
      FAILED(puesta->get_Profiles(&perfiles))) {
    return false;
  }
  BSTR puertos_crudos = nullptr;
  if (FAILED(puesta->get_LocalPorts(&puertos_crudos))) { return false; }
  const Texto puertos(puertos_crudos);
  BSTR aplicacion_crudos = nullptr;
  if (FAILED(puesta->get_ApplicationName(&aplicacion_crudos))) { return false; }
  const Texto aplicacion(aplicacion_crudos);
  BSTR remotas_crudos = nullptr;
  if (FAILED(puesta->get_RemoteAddresses(&remotas_crudos))) { return false; }
  const Texto remotas(remotas_crudos);
  const long perfiles_pedidos = NET_FW_PROFILE2_DOMAIN | NET_FW_PROFILE2_PRIVATE | (regla.publicas ? NET_FW_PROFILE2_PUBLIC : 0);
  return prendida != VARIANT_FALSE && accion == NET_FW_ACTION_ALLOW && direccion == NET_FW_RULE_DIR_IN &&
         protocolo == (regla.udp ? NET_FW_IP_PROTOCOL_UDP : NET_FW_IP_PROTOCOL_TCP) &&
         (perfiles & perfiles_pedidos) == perfiles_pedidos &&
         igual(puertos, std::to_wstring(regla.puerto)) && igual(aplicacion, programa) &&
         igual(remotas, regla.solo_red_local ? L"LocalSubnet" : L"*");
}

EstadoDelFirewall mirar_moderna(INetFwPolicy2& politica, const std::vector<ReglaDeFirewall>& reglas, const std::wstring& programa) {
  long perfiles = 0;
  if (FAILED(politica.get_CurrentProfileTypes(&perfiles))) { return EstadoDelFirewall::no_se_sabe; }
  bool prendido = false;
  const NET_FW_PROFILE_TYPE2 posibles[] = {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC};
  for (const auto perfil : posibles) {
    if ((perfiles & perfil) == 0) { continue; }
    VARIANT_BOOL si = VARIANT_FALSE;
    if (SUCCEEDED(politica.get_FirewallEnabled(perfil, &si)) && si != VARIANT_FALSE) { prendido = true; }
  }
  if (!prendido) { return EstadoDelFirewall::apagado; }
  INetFwRules* crudas = nullptr;
  if (FAILED(politica.get_Rules(&crudas)) || crudas == nullptr) { return EstadoDelFirewall::no_se_sabe; }
  const Com<INetFwRules> lista(crudas);
  for (const auto& regla : reglas) {
    if (!regla_moderna_bien(*lista, regla, programa)) { return EstadoDelFirewall::faltan; }
  }
  return EstadoDelFirewall::puestas;
}

EstadoDelFirewall mirar_xp(INetFwMgr& gestor, const std::vector<ReglaDeFirewall>& reglas) {
  INetFwPolicy* politica_cruda = nullptr;
  if (FAILED(gestor.get_LocalPolicy(&politica_cruda)) || politica_cruda == nullptr) { return EstadoDelFirewall::no_se_sabe; }
  const Com<INetFwPolicy> politica(politica_cruda);
  INetFwProfile* perfil_crudo = nullptr;
  if (FAILED(politica->get_CurrentProfile(&perfil_crudo)) || perfil_crudo == nullptr) { return EstadoDelFirewall::no_se_sabe; }
  const Com<INetFwProfile> perfil(perfil_crudo);
  VARIANT_BOOL prendido = VARIANT_FALSE;
  if (FAILED(perfil->get_FirewallEnabled(&prendido))) { return EstadoDelFirewall::no_se_sabe; }
  if (prendido == VARIANT_FALSE) { return EstadoDelFirewall::apagado; }
  VARIANT_BOOL sin_excepciones = VARIANT_FALSE;
  if (FAILED(perfil->get_ExceptionsNotAllowed(&sin_excepciones))) { return EstadoDelFirewall::no_se_sabe; }
  if (sin_excepciones != VARIANT_FALSE) { return EstadoDelFirewall::faltan; }
  INetFwOpenPorts* puertos_crudos = nullptr;
  if (FAILED(perfil->get_GloballyOpenPorts(&puertos_crudos)) || puertos_crudos == nullptr) { return EstadoDelFirewall::no_se_sabe; }
  const Com<INetFwOpenPorts> puertos(puertos_crudos);
  for (const auto& regla : reglas) {
    INetFwOpenPort* cruda = nullptr;
    if (FAILED(puertos->Item(regla.puerto, regla.udp ? NET_FW_IP_PROTOCOL_UDP : NET_FW_IP_PROTOCOL_TCP, &cruda)) || cruda == nullptr) {
      return EstadoDelFirewall::faltan;
    }
    const Com<INetFwOpenPort> puerto(cruda);
    VARIANT_BOOL habilitado = VARIANT_FALSE;
    NET_FW_SCOPE alcance = NET_FW_SCOPE_ALL;
    if (FAILED(puerto->get_Enabled(&habilitado)) || FAILED(puerto->get_Scope(&alcance))) { return EstadoDelFirewall::faltan; }
    if (habilitado == VARIANT_FALSE || alcance != (regla.solo_red_local ? NET_FW_SCOPE_LOCAL_SUBNET : NET_FW_SCOPE_ALL)) {
      return EstadoDelFirewall::faltan;
    }
  }
  return EstadoDelFirewall::puestas;
}

int pedir_permiso(std::uint16_t puerto, bool publicas) {
  const std::wstring programa = este_programa();
  if (programa.empty()) { return static_cast<int>(protocolo::SalidaServidor::error); }
  const std::wstring parametros = std::wstring(kOpcionFirewallConPermiso) + L" " + std::to_wstring(puerto) + (publicas ? L" 1" : L" 0");
  SHELLEXECUTEINFOW pedido{};
  pedido.cbSize = static_cast<DWORD>(sizeof(pedido));
  pedido.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
  pedido.lpVerb = L"runas";
  pedido.lpFile = programa.c_str();
  pedido.lpParameters = parametros.c_str();
  pedido.nShow = SW_HIDE;
  if (ShellExecuteExW(&pedido) == FALSE || pedido.hProcess == nullptr) { return static_cast<int>(protocolo::SalidaServidor::error); }
  const antivirus::Manija proceso(pedido.hProcess);
  if (WaitForSingleObject(proceso.get(), kEsperaDelPermiso) != WAIT_OBJECT_0) { return static_cast<int>(protocolo::SalidaServidor::error); }
  DWORD codigo = 0;
  if (GetExitCodeProcess(proceso.get(), &codigo) == FALSE) { return static_cast<int>(protocolo::SalidaServidor::error); }
  return static_cast<int>(codigo);
}
}

std::wstring este_programa() {
  std::vector<wchar_t> ruta(32768);
  const DWORD largo = GetModuleFileNameW(nullptr, ruta.data(), static_cast<DWORD>(ruta.size()));
  if (largo == 0 || largo >= ruta.size()) { return std::wstring(); }
  return std::wstring(ruta.data(), largo);
}

std::vector<ReglaDeFirewall> reglas_de_firewall(std::uint16_t puerto, bool publicas, bool con_red_local, bool con_udp) {
  if (puerto < kPuertoMinimoFirewall || puerto == red::kPuertoRedLocal) { return std::vector<ReglaDeFirewall>(); }
  std::vector<ReglaDeFirewall> reglas;
  reglas.push_back({L"Ventrik TCP " + std::to_wstring(puerto), puerto, false, false, publicas});
  if (con_udp) { reglas.push_back({L"Ventrik UDP " + std::to_wstring(puerto), puerto, true, false, publicas}); }
  if (con_red_local) {
    reglas.push_back({L"Ventrik UDP " + std::to_wstring(red::kPuertoRedLocal), red::kPuertoRedLocal, true, true, false});
  }
  return reglas;
}

bool poner_reglas(const std::vector<ReglaDeFirewall>& reglas, const std::wstring& programa) {
  if (reglas.empty() || programa.empty()) { return false; }
  const ConCom com;
  if (const auto politica = crear<INetFwPolicy2>(__uuidof(NetFwPolicy2))) { return poner_moderna(*politica, reglas, programa); }
  if (const auto gestor = crear<INetFwMgr>(__uuidof(NetFwMgr))) { return poner_xp(*gestor, reglas); }
  return false;
}

EstadoDelFirewall reglas_puestas(const std::vector<ReglaDeFirewall>& reglas, const std::wstring& programa) {
  if (reglas.empty() || programa.empty()) { return EstadoDelFirewall::no_se_sabe; }
  const ConCom com;
  if (const auto politica = crear<INetFwPolicy2>(__uuidof(NetFwPolicy2))) { return mirar_moderna(*politica, reglas, programa); }
  if (const auto gestor = crear<INetFwMgr>(__uuidof(NetFwMgr))) { return mirar_xp(*gestor, reglas); }
  return EstadoDelFirewall::no_se_sabe;
}

bool leer_puerto(std::wstring_view texto, std::uint16_t& puerto) {
  std::uint32_t valor = 0;
  if (texto.empty() || texto.size() > 5 || texto.front() == L'0') {
    return false;
  }
  for (const wchar_t letra : texto) {
    if (letra < L'0' || letra > L'9') {
      return false;
    }
    valor = valor * 10 + static_cast<std::uint32_t>(letra - L'0');
  }
  if (valor > 65535) {
    return false;
  }
  puerto = static_cast<std::uint16_t>(valor);
  return true;
}

int abrir_en_el_firewall(std::uint16_t puerto, bool publicas, bool con_red_local, bool con_udp) {
  const auto reglas = reglas_de_firewall(puerto, publicas, con_red_local, con_udp);
  if (reglas.empty()) { return static_cast<int>(protocolo::SalidaServidor::uso); }
  const std::wstring programa = este_programa();
  if (programa.empty()) { return static_cast<int>(protocolo::SalidaServidor::error); }
  if (poner_reglas(reglas, programa)) { return static_cast<int>(protocolo::SalidaServidor::bien); }
  return static_cast<int>(protocolo::SalidaServidor::error);
}

std::optional<int> atender_opciones_de_firewall(int cantidad, const wchar_t* const* argumentos, bool es_relay, bool con_udp) {
  if (cantidad < 2 || argumentos == nullptr) { return std::nullopt; }
  const std::wstring_view opcion(argumentos[1]);
  const bool publicas_pedidas = !es_relay && opcion == kOpcionFirewallPublicas;
  if (cantidad == 3 && (opcion == kOpcionFirewall || publicas_pedidas)) {
    std::uint16_t puerto = 0;
    if (!leer_puerto(argumentos[2], puerto) || puerto < kPuertoMinimoFirewall || puerto == red::kPuertoRedLocal) {
      return static_cast<int>(protocolo::SalidaServidor::uso);
    }
    const bool publicas = es_relay || publicas_pedidas;
    if (es_administrador()) {
      return abrir_en_el_firewall(puerto, publicas, !es_relay, con_udp);
    }
    return pedir_permiso(puerto, publicas);
  }
  if (cantidad == 4 && opcion == kOpcionFirewallConPermiso) {
    std::uint16_t puerto = 0;
    const std::wstring_view publicas(argumentos[3]);
    if (!leer_puerto(argumentos[2], puerto) || puerto < kPuertoMinimoFirewall || puerto == red::kPuertoRedLocal ||
        (publicas != L"0" && publicas != L"1")) {
      return static_cast<int>(protocolo::SalidaServidor::uso);
    }
    if (!es_administrador()) { return static_cast<int>(protocolo::SalidaServidor::error); }
    return abrir_en_el_firewall(puerto, publicas == L"1", !es_relay, con_udp);
  }
  return std::nullopt;
}

TipoDeRed tipo_de_red_de(long perfiles) {
  if ((perfiles & NET_FW_PROFILE2_PUBLIC) != 0) {
    return TipoDeRed::publica;
  }
  if ((perfiles & (NET_FW_PROFILE2_DOMAIN | NET_FW_PROFILE2_PRIVATE)) != 0) {
    return TipoDeRed::privada;
  }
  return TipoDeRed::no_se_sabe;
}

TipoDeRed tipo_de_red() {
  const ConCom com;
  const auto politica = crear<INetFwPolicy2>(__uuidof(NetFwPolicy2));
  if (!politica) {
    return TipoDeRed::no_se_sabe;
  }
  long perfiles = 0;
  if (!SUCCEEDED(politica->get_CurrentProfileTypes(&perfiles))) {
    return TipoDeRed::no_se_sabe;
  }
  return tipo_de_red_de(perfiles);
}
}

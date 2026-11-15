# Pedido 66-29: `src/server/puente_relay.h`, la fachada del puente

Archivo: `src/server/puente_relay.h` (va en el contexto). Hoy tiene una clase `PuenteRelay` vacía, con funciones en línea que no hacen nada y que usa `servidor.cpp`. Hay que **sumar** la fachada nueva y **dejar** las viejas tal cual hasta otro pedido:
`bool iniciar(const protocolo::ConfigDeRed&) { return false; }`, `std::vector<const red::Socket*> sockets() const { return {}; }`, `void atender(Instante) {}` y `void atender_udp(const protocolo::ControlUdp&, const red::Direccion&, Instante) {}`.
Las que ya están, `estado()` y `cerrar()`, se reemplazan por las de abajo.

## Contenido

Includes: `<array>`, `<cstdint>`, `<map>`, `<memory>`, `<optional>`, `<set>`, `<vector>`, `"common/cifrado/huella.h"`, `"common/cifrado/identidad.h"`, `"common/cifrado/tls.h"`, `"common/protocol/caminos.h"`, `"common/protocol/pedidos.h"`, `"common/protocol/relay.h"`, `"common/red/red.h"`, `"server/base.h"` (de ahí sale `HuellaLentaGuardada { std::array<std::uint8_t,32> huella_lenta; std::uint64_t vence_ms; }`), `"server/proteccion.h"`, `"server/puente_consulta.h"`, `"server/puente_partes.h"`.

```cpp
namespace ventrik::servidor {
class PuenteRelay {
 public:
  bool iniciar(const protocolo::ConfigDeRed& config, const cifrado::IdentidadServidor& identidad, EnviarUdp enviar,
               Instante ahora);
  std::vector<const red::Socket*> para_leer() const;
  std::vector<const red::Socket*> para_escribir() const;
  Instante espera(Instante ahora) const;
  void atender(Instante ahora, const PuedeEntrar& puede_entrar);
  std::vector<NuevaPorRelay> tomar_nuevas();
  void atender_control(const protocolo::ControlUdp& control, const red::Direccion& origen, Instante ahora);
  void admitida(const protocolo::Pase32& pase);
  void cortar(const red::Direccion& ip, std::uint32_t segundos);
  void salio(const protocolo::Pase32& pase);
  void alta_de_voz(const protocolo::Pase32& pase, std::uint64_t numero);
  void baja_de_voz(std::uint64_t numero);
  void codigos(const std::vector<HuellaLentaGuardada>& activos);
  bool pide_codigos();
  std::optional<cifrado::Huella::Bytes> anotado_en() const;
  protocolo::EstadoRelay estado() const { return estado_; }
  void cerrar() {
    prendido_ = false;
    consulta_.reset();
    datos_.cerrar();
    eleccion_.cerrar();
    destinos_.clear();
    entregadas_.clear();
    numeros_por_relay_.clear();
    enviados_.clear();
    pedir_codigos_ = false;
    anotada_ = false;
    estado_ = protocolo::EstadoRelay::apagado;
  }

  (acá las cuatro viejas en línea, letra por letra)

 private:
  struct Entregada {
    red::Direccion ip;
    bool admitida = false;
  };
  void olvidar();
  void atender_consulta(Instante ahora, const PuedeEntrar& puede_entrar);
  void recibir_personas(Instante ahora, const PuedeEntrar& puede_entrar);
  void caida(Instante ahora);
  void mandar_aviso(Instante ahora);

  bool prendido_ = false;
  EnviarUdp enviar_;
  const cifrado::IdentidadServidor* identidad_ = nullptr;
  std::unique_ptr<cifrado::ConfigTls> config_;
  EleccionDeRelay eleccion_;
  std::unique_ptr<ConsultaAlRelay> consulta_;
  std::vector<red::Direccion> destinos_;
  DatosDelRelay datos_;
  std::map<protocolo::Pase32, Entregada> entregadas_;
  std::set<std::uint64_t> numeros_por_relay_;
  std::vector<std::array<std::uint8_t, protocolo::kBytesHuellaLenta>> enviados_;
  bool pedir_codigos_ = false;
  bool anotada_ = false;
  Instante ultimo_udp_{};
  protocolo::EstadoRelay estado_ = protocolo::EstadoRelay::apagado;
};
}
```

## Qué no hacer

- Nada de comentarios. No definas ninguna función nueva acá salvo `estado()` y `cerrar()` en línea, tal cual están arriba (`cerrar()` no llama a ninguna privada: `servidor.cpp` ya la usa y las privadas se escriben en otro pedido).
- No borres ni cambies las cuatro viejas en línea.
- Devolvé `src/server/puente_relay.h` entero.

# Pedido 66-26: `src/server/puente_consulta.h` (nuevo)

Archivo: `src/server/puente_consulta.h`, cabecera nueva, solo declaraciones (las funciones van en otros pedidos).

## Contenido exacto

`#pragma once` y estos includes: `<cstddef>`, `<memory>`, `<optional>`, `<vector>`, `"common/cifrado/identidad.h"`, `"common/cifrado/tls.h"`, `"common/protocol/caminos.h"`, `"common/protocol/marcos.h"`, `"common/protocol/pedidos.h"`, `"common/protocol/relay.h"`, `"common/red/red.h"`, `"relay/consulta.h"`, `"server/puente_partes.h"`.

```cpp
namespace ventrik::servidor {
class ConsultaAlRelay {
 public:
  enum class Fase { conectando, cifrando, esperando_desafio, trabajando, esperando_anotado, anotada, caida };
  ConsultaAlRelay(const protocolo::RelayConocido& relay, std::vector<red::Direccion> destinos,
                  const cifrado::ConfigTls& config, const cifrado::IdentidadServidor& identidad, Instante ahora);
  ConsultaAlRelay(const ConsultaAlRelay&) = delete;
  ConsultaAlRelay& operator=(const ConsultaAlRelay&) = delete;
  void atender(Instante ahora);
  Fase fase() const { return fase_; }
  const red::Socket* socket() const;
  bool quiere_escribir() const;
  Instante espera(Instante ahora) const;
  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    if (consulta_ && fase_ == Fase::anotada) {
      consulta_->mandar(mensaje);
    }
  }
  std::vector<protocolo::RelayPersonaNueva> tomar_personas();
  const std::optional<protocolo::RelayAnotado>& anotado() const { return anotado_; }
  const std::optional<protocolo::RelayTestigo>& testigo() const { return testigo_; }
  const protocolo::RelayConocido& relay() const { return relay_; }
  std::vector<red::Direccion> en_uso() const {
    return destino_ < destinos_.size() ? std::vector<red::Direccion>{destinos_[destino_]} : std::vector<red::Direccion>{};
  }
  const std::optional<protocolo::MotivoRelay>& negada() const { return negada_; }

 private:
  void conectar_siguiente(Instante ahora);
  void avanzar(Instante ahora);
  void trabajar(Instante ahora);
  void leer(const protocolo::Marco& marco, Instante ahora);
  void caer();

  protocolo::RelayConocido relay_;
  std::vector<red::Direccion> destinos_;
  const cifrado::ConfigTls& config_;
  const cifrado::IdentidadServidor& identidad_;
  std::size_t destino_ = 0;
  red::Socket conectando_;
  Instante intento_{};
  std::unique_ptr<relay::ConexionDeConsulta> consulta_;
  Fase fase_ = Fase::conectando;
  std::optional<protocolo::RelayDesafio> desafio_;
  std::uint64_t siguiente_ = 0;
  Instante limite_{};
  Instante ultimo_envio_{};
  std::vector<protocolo::RelayPersonaNueva> personas_;
  std::optional<protocolo::RelayAnotado> anotado_;
  std::optional<protocolo::RelayTestigo> testigo_;
  std::optional<protocolo::MotivoRelay> negada_;
};

class DatosDelRelay {
 public:
  bool abrir(const std::vector<red::Direccion>& relay, const protocolo::Pase32& pase, const red::Direccion& ip,
             Instante ahora);
  void atender(Instante ahora);
  std::vector<const red::Socket*> sockets() const;
  std::vector<NuevaPorRelay> tomar();
  std::vector<protocolo::Pase32> tomar_fallidas();
  std::size_t a_medio_abrir() const { return abriendo_.size(); }
  void cerrar();

 private:
  struct Abriendo {
    red::Socket socket;
    red::Direccion ip;
    protocolo::Pase32 pase{};
    Instante limite{};
  };
  std::vector<Abriendo> abriendo_;
  std::vector<NuevaPorRelay> listas_;
  std::vector<protocolo::Pase32> fallidas_;
};
}
```

## Qué no hacer

- Nada de comentarios. No definas ninguna función acá salvo las que están en línea arriba.
- No agregues nada más que lo de arriba.
- Devolvé `src/server/puente_consulta.h` entero.

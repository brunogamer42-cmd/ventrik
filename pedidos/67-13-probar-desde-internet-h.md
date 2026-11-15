# 67-13: el contrato de «Probar desde internet» (src/client/probar_desde_internet.h, nuevo)

Devolvé `src/client/probar_desde_internet.h` entero. Es un archivo nuevo: solo declaraciones, nada de cuerpos salvo lo que se dice acá.

## Contenido
- `#pragma once`. Includes, en este orden: `<atomic>`, `<chrono>`, `<cstdint>`, `<functional>`, `<mutex>`, `<optional>`, `<string>`, `<thread>`, una línea en blanco, `"common/protocol/caminos.h"`, `"common/protocol/pedidos.h"`, `"common/red/red.h"`.
- Todo dentro de `namespace ventrik::cliente {`.
- `constexpr std::chrono::milliseconds kPlazoDeLaPrueba{30000};`
- `enum class Alcance : std::uint8_t { sin_probar, responde, no_responde, misma_red, demasiadas, sin_relay, no_se_abrio };` (en ese orden, empieza en 0).
- ```
  struct PruebaDesdeInternet {
    Alcance alcance = Alcance::sin_probar;
    std::optional<red::Direccion> ip_publica;
    protocolo::EstadoUpnp upnp = protocolo::EstadoUpnp::apagado;
  };
  ```
- `using AbrirPuerto = std::function<std::optional<protocolo::EstadoUpnp>(const protocolo::NumeroDePrueba& numero, const red::Direccion& relay)>;`
- `PruebaDesdeInternet probar_desde_internet(const protocolo::RelayConocido& relay, std::uint16_t puerto, const AbrirPuerto& abrir, std::chrono::milliseconds plazo, const red::Socket* cancelar = nullptr);`
- ```
  struct PedidoDePrueba {
    protocolo::RelayConocido relay;
    std::uint16_t puerto = 0;
    bool upnp = false;
    bool publicas = false;
    bool pedir_firewall = false;
    std::wstring carpeta;
    AbrirPuerto abrir;
  };
  ```
- La clase `PruebaEnCurso`, con el molde de `BusquedaRedLocal` (src/client/busqueda_red_local.h):
  ```
  class PruebaEnCurso {
   public:
    explicit PruebaEnCurso(std::function<void()> al_terminar = {});
    ~PruebaEnCurso();
    PruebaEnCurso(const PruebaEnCurso&) = delete;
    PruebaEnCurso& operator=(const PruebaEnCurso&) = delete;

    bool empezar(PedidoDePrueba pedido);
    bool probando() const { return probando_; }
    void cancelar();
    void parar();
    std::optional<PruebaDesdeInternet> resultado();

   private:
    void trabajar(const PedidoDePrueba& pedido);

    std::function<void()> al_terminar_;
    std::atomic<bool> cortar_{false};
    std::atomic<bool> probando_{false};
    std::mutex candado_;
    std::optional<PruebaDesdeInternet> resultado_;
    red::Despertador cancelar_;
    std::thread hilo_;
  };
  ```

## Reglas
Sin comentarios. Nada más que lo de arriba.

## Prueba
`tests/prueba_hostear_red.cpp`: «Probar desde internet: los tipos*».

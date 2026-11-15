# Pedido 66-33: `src/server/servidor_relay.cpp` (nuevo)

Archivo nuevo `src/server/servidor_relay.cpp`, namespace `ventrik::servidor`. Define tres funciones privadas de `Servidor` (declaradas en `server/servidor.h`, en el contexto): `atender_puente`, `sin_voz` y `pedir_codigos`. Este archivo no ve `Servidor::Conexion` por dentro: no la uses.

Lo que se usa (ya existe):

- Miembros de `Servidor`: `puente_` (`PuenteRelay`, server/puente_relay.h), `voz_` (`std::unique_ptr<Voz>`), `base_` (`ServicioBase`).
- `bool Servidor::puede_conectarse(const red::Direccion& ip)` y `bool Servidor::sumar_conexion(red::Socket socket, const red::Direccion& origen, std::optional<protocolo::Pase32> por_relay)` (están en otro archivo; solo se llaman).
- `PuenteRelay`: `void atender(Instante ahora, const PuedeEntrar& puede_entrar)` con `using PuedeEntrar = std::function<bool(const red::Direccion&)>`; `std::vector<NuevaPorRelay> tomar_nuevas()` con `struct NuevaPorRelay { red::Socket socket; red::Direccion ip; protocolo::Pase32 pase{}; }`; `void salio(const protocolo::Pase32&)`; `bool pide_codigos()`; `std::optional<cifrado::Huella::Bytes> anotado_en() const`; `void codigos(const std::vector<HuellaLentaGuardada>& activos)`; `void baja_de_voz(std::uint64_t numero)`.
- `Voz`: `std::uint64_t numero_de(std::uint32_t id) const` (0 = no tiene) y `void baja(std::uint32_t id)`.
- `bool ServicioBase::pedir(Trabajo trabajo)` con `using Trabajo = std::function<std::function<void()>(Base&)>` (el trabajo corre en el hilo de la base; la función que devuelve corre después en el hilo del servidor).
- `std::vector<HuellaLentaGuardada> Base::huellas_lentas(const cifrado::Huella::Bytes& relay, std::uint64_t ahora_ms)`, con `struct HuellaLentaGuardada { std::array<std::uint8_t,32> huella_lenta; std::uint64_t vence_ms; }`.
- `cifrado::borrar(gsl::span<std::uint8_t>)` (common/cifrado/secreto.h).

## Comportamiento

1. Includes: `"server/servidor.h"`, `<cstdint>`, `<functional>`, `<optional>`, `<utility>`, `<vector>`, `"common/cifrado/secreto.h"`, `"server/consulta.h"` (de ahí sale `std::uint64_t ventrik::servidor::ahora_ms()`, en línea: usala, no escribas otra).
2. (Sin namespace anónimo: no hace falta ninguna función propia.)
3. `atender_puente(ahora)`:
   - `puente_.atender(ahora, [this](const red::Direccion& ip) { return puede_conectarse(ip); });`
   - por cada `nueva` de `puente_.tomar_nuevas()` (tomada por valor o `auto&`): `const auto pase = nueva.pase;` y si `!sumar_conexion(std::move(nueva.socket), nueva.ip, pase)`, `puente_.salio(pase);`
   - al final, `if (puente_.pide_codigos()) { pedir_codigos(); }`
4. `sin_voz(id)`: `if (const auto numero = voz_->numero_de(id)) { puente_.baja_de_voz(numero); }` y después `voz_->baja(id);`
5. `pedir_codigos()`:
   - `const auto relay = puente_.anotado_en();` si no tiene valor, vuelve.
   - `base_.pedir([this, huella = *relay, cuando = ahora_ms()](Base& base) -> std::function<void()> { ... });`
   - Dentro: `auto activos = base.huellas_lentas(huella, cuando);` y devuelve `[this, huella, activos = std::move(activos)]() mutable { if (puente_.anotado_en() == huella) { puente_.codigos(activos); } for (auto& activo : activos) { cifrado::borrar(activo.huella_lenta); } }`.
   - El `bool` que devuelve `pedir` no se usa (si la cola está llena, el próximo pedido los vuelve a mandar).

## Qué no hacer

- Nada de comentarios. Nada de `memcpy`/`new`/`delete`. Nunca registres ni muestres pases, números de voz, huellas lentas ni direcciones.
- No uses `Servidor::Conexion`, `conexiones_` ni nada de servidor.cpp que no esté en la cabecera.
- Clásica (VS2017, /W4 /WX): sin parámetros sin usar, sin conversiones que pierdan datos.
- Devolvé `src/server/servidor_relay.cpp` entero.

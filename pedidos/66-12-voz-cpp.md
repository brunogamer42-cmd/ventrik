# Pedido 66-12: voz atada al número secreto en `src/server/voz.cpp`

Archivo: `src/server/voz.cpp`. `voz.h` ya tiene todo lo nuevo declarado (no se cambia): `Persona::numero`, `Pendiente::numero` (`Pendiente` tiene constructor `Pendiente(origen, std::move(sesion), limite)` y `numero` se pone después; no se puede armar con llaves de 4 campos), `con_numero_` (declarado justo después de `enviar_`), `numeros_`, `en_curso_` (`const Persona*`), `salida_`, y las funciones nuevas `por_numero`, `nuevo_numero`, `reindexar`, `numero_de`, el `alta` nuevo `alta(id, canal, ahora, derivar)` (los cinco ya están escritos en `voz_numeros.cpp`, no los escribas), y las sobrecargas nuevas:

```cpp
void atender(Persona& persona, const red::Direccion& origen, gsl::span<const std::uint8_t> registro, Instante ahora);
std::optional<std::uint32_t> saludar(Persona& persona, gsl::span<const std::uint8_t> registro,
                                     const red::Direccion& origen, Instante ahora);
```

De `common/protocol/relay.h` (agregá `#include "common/protocol/relay.h"`): `std::optional<DatagramaConNumero> separar_numero(gsl::span<const std::uint8_t> datos);` (da `{std::uint64_t numero; gsl::span<const std::uint8_t> resto;}`, nunca número 0, resto de 1 o más bytes) y `bool poner_numero(std::uint64_t numero, gsl::span<const std::uint8_t> resto, std::vector<std::uint8_t>& salida);`. De `tls.h`: `bool reiniciar(const red::Direccion& otro, std::uint64_t numero);` y `void cambiar_otro(const red::Direccion& otro);`.

## Idea

Cada datagrama de voz llega como `[u64 número][registro DTLS]`. La persona se busca por el número (no por la dirección ni por la IP). Lo que sale hacia una persona lleva su número delante. Las comprobaciones de IP se van.

## Cambios, uno por uno

1. Se borra la línea `VENTRIK_PENDIENTE("el UDP de la voz tiene que venir de la misma IP que el TCP: revisarlo con el relay (etapa 6)")`. La otra `VENTRIK_PENDIENTE` queda.

2. Constructor: en la lista de inicialización, después de `enviar_(std::move(enviar))`:
```cpp
      con_numero_([this](const red::Direccion& destino, gsl::span<const std::uint8_t> registro) {
        if (en_curso_ != nullptr && protocolo::poner_numero(en_curso_->numero, registro, salida_)) {
          enviar_(destino, salida_);
        }
      }),
```

3. `alta` viejo (el que recibe `IpDeTope ip`): queda como reenvío al nuevo:
```cpp
  baja(id);
  auto clave = alta(id, canal, ahora, derivar);
  if (clave) {
    buscar(id)->ip = ip;
  }
  return clave;
```

4. `nueva_clave`: el `return` pasa a ser `return protocolo::ClaveVoz{persona.identidad, fija_, persona.numero};` (así `renovar` conserva el número; `renovar` no cambia).

5. `baja(id)`: primero `const std::uint64_t numero = numero_de(id);`. Borra las personas con ese id como hoy; los pendientes se borran por `pendiente.numero == numero` (en vez de `marca() == id`); al final `reindexar();`.

6. `recibir(origen, datagrama, ahora)` queda:
```cpp
  const auto separado = ok() ? protocolo::separar_numero(datagrama) : std::nullopt;
  Persona* persona = separado ? por_numero(separado->numero) : nullptr;
  if (persona == nullptr || separado->resto[0] == 0) {
    return std::nullopt;
  }
  const auto registro = separado->resto;
  const bool saludando = std::any_of(pendientes_.begin(), pendientes_.end(), [&](const Pendiente& pendiente) {
    return pendiente.numero == persona->numero && pendiente.origen == origen;
  });
  if (!persona->sesion || saludando || !solo_datos_cifrados(registro)) {
    return saludar(*persona, registro, origen, ahora);
  }
  if (persona->datagramas.tomar(ahora)) {
    atender(*persona, origen, registro, ahora);
  }
  return std::nullopt;
```
Número desconocido o ilegible: se tira sin gastar nada y sin contestar.

7. `revisar`: en el bucle de pendientes, la condición queda con `en_curso_` puesto (el apretón puede reenviar y el envío necesita el número):
```cpp
    en_curso_ = por_numero(pendiente.numero);
    if (en_curso_ == nullptr || ahora >= pendiente.limite || pendiente.sesion->apreton() != cifrado::Paso::esperar_lectura) {
      pendiente.sesion.reset();
    }
    en_curso_ = nullptr;
```

8. `elegir(sesion, identidad)`: ya no recorre las personas ni mira la IP. Solo la persona en curso:
```cpp
  Persona* persona = en_curso_ != nullptr ? por_numero(en_curso_->numero) : nullptr;
  if (persona != nullptr && identidad.size() == persona->identidad.size() &&
      mbedtls_ct_memcmp(persona->identidad.data(), identidad.data(), identidad.size()) == 0) {
    sesion.marcar(persona->id);
    return persona->clave.bytes();
  }
  return {};
```

9. `atender` nuevo (`persona, origen, registro, ahora`): es el cuerpo del `atender` de hoy con estos cambios:
   - Arriba: `bool otro_origen = !(origen == persona.direccion);`.
   - Cada `persona.sesion->leer(...)` va entre `en_curso_ = &persona;` y `en_curso_ = nullptr;`.
   - Si `leer` no da `listo`: la sesión se resetea solo si el paso no es `esperar_lectura` Y `!otro_origen` (un registro malo desde otra dirección nunca corta la sesión ni cambia nada). Después `return`.
   - Recién cuando un `leer` da `listo` y `otro_origen` es true: `persona.direccion = origen; persona.sesion->cambiar_otro(origen); otro_origen = false;`. Nunca se manda nada a la dirección nueva antes de eso.
   - El `escribir(*persona.sesion, respuesta)` del Pong va entre `en_curso_ = &persona;` y `en_curso_ = nullptr;`.
   - Lo demás (medio_subida → `reenviar`, ping → pong, tope de lecturas) igual que hoy.
   
   El `atender` viejo (`persona, datagrama, ahora`) queda de una línea: `atender(persona, persona.direccion, datagrama, ahora);`.

10. `reenviar`: el `escribir(*oyente.sesion, datagrama_);` va entre `en_curso_ = &oyente;` y `en_curso_ = nullptr;`.

11. `saludar` nuevo (`persona, registro, origen, ahora`), reemplaza al viejo (se BORRA la definición del `saludar` viejo de tres parámetros; su declaración en el .h queda, no se usa):
```cpp
  if (!persona.saludos.tomar(ahora)) {
    return std::nullopt;
  }
  const auto pendiente = std::find_if(pendientes_.begin(), pendientes_.end(), [&](const Pendiente& cual) {
    return cual.numero == persona.numero && cual.origen == origen;
  });
  if (pendiente != pendientes_.end()) {
    pendiente->sesion->entregar(registro);
    en_curso_ = &persona;
    const auto paso = pendiente->sesion->apreton();
    en_curso_ = nullptr;
    if (paso == cifrado::Paso::esperar_lectura) {
      return std::nullopt;
    }
    std::optional<std::uint32_t> atada;
    if (paso == cifrado::Paso::listo && pendiente->sesion->marca() == persona.id) {
      // lo mismo de hoy: persona.sesion = std::move(pendiente->sesion); persona.direccion = origen;
      // las dos Cubeta nuevas (paquetes, datagramas) con `ahora`; persona.ultimo = ahora; atada = persona.id;
    }
    pendientes_.erase(pendiente);
    return atada;
  }
  pendientes_.erase(std::remove_if(pendientes_.begin(), pendientes_.end(),
                                   [&](const Pendiente& cual) { return cual.numero == persona.numero; }),
                    pendientes_.end());
  if (pendientes_.size() >= opciones_.pendientes_en_total || !cubeta_escucha_.tomar(ahora)) {
    return std::nullopt;
  }
  if (!escucha_) {
    escucha_ = std::make_unique<cifrado::SesionTls>(*configs_[algoritmo_], con_numero_, origen);
  }
  if (!escucha_->reiniciar(origen, persona.numero)) {
    escucha_.reset();
    return std::nullopt;
  }
  const auto antes = escucha_->datagramas_enviados();
  escucha_->entregar(registro);
  en_curso_ = &persona;
  const auto paso = escucha_->apreton();
  en_curso_ = nullptr;
  if (paso == cifrado::Paso::esperar_lectura && escucha_->datagramas_enviados() > antes) {
    Pendiente nuevo(origen, std::move(escucha_), ahora + opciones_.plazo_saludo);
    nuevo.numero = persona.numero;
    pendientes_.push_back(std::move(nuevo));
  }
  return std::nullopt;
```
(los comentarios de arriba son solo para este pedido: en el código va lo que dicen, sin comentarios). Topes: 1 pendiente por número (el nuevo reemplaza al viejo) y `pendientes_en_total` (64) en total. Ya no se usa `pendientes_por_ip` ni `ip_de_tope` en ningún lado del archivo, ni `Persona::ip` salvo en el `alta` viejo (punto 3).

## Qué no hacer

- Nada de comentarios en el código. Nada de memcpy ni new/delete.
- Nunca registrar el número (es secreto).
- No escribir `numero_de`, `por_numero`, `nuevo_numero`, `reindexar` ni el `alta` nuevo (ya están en `voz_numeros.cpp`).
- No tocar `ajustar`, `proxima_rotacion`, `renovar`, `mover`, `silencio`, `silenciados`, `susurros`, `tiene_voz`, `escribir`, `buscar`, `solo_datos_cifrados`.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/server/voz.cpp` entero.

# Pedido 66-88: `src/client/guardados.cpp`, dos servidores detrás del mismo relay no se pisan

Archivo que ya existe: devolvelo entero, con solo estos cuatro cambios. No toques nada más.

Contexto: un servidor al que se entra solo por relay queda guardado con la dirección del relay. Dos servidores distintos detrás del mismo relay tienen la misma dirección y distinta huella; hoy el segundo pisa al primero. Regla nueva: dos guardados en la misma dirección pueden convivir solo si los dos tienen `caminos.relay` y ninguno conoce la huella del otro. `conoce_huella` ya está declarada en `client/guardados.h`.

## 1. Función nueva en el namespace anónimo

Justo antes de `bool son_validos(const Guardados& guardados) {` (está dentro del namespace anónimo), agregá:
```cpp
bool chocan(const ServidorGuardado& a, const ServidorGuardado& b) {
  return a.direccion == b.direccion && (!a.caminos.relay || !b.caminos.relay || conoce_huella(a, b.huella) ||
                                        conoce_huella(b, a.huella));
}
```

## 2. `son_validos` usa `chocan`

En `son_validos(const Guardados&)`, la lambda del `std::any_of`
```cpp
        std::any_of(servidores.begin(), servidor, [&servidor](const ServidorGuardado& otro) {
          return otro.direccion == servidor->direccion;
        })) {
```
pasa a
```cpp
        std::any_of(servidores.begin(), servidor,
                    [&servidor](const ServidorGuardado& otro) { return chocan(otro, *servidor); })) {
```

## 3. `buscar_guardado` de 3 argumentos

Justo después de la función `buscar_guardado(Guardados& guardados, const red::Direccion& direccion)` (que se queda igual), agregá:
```cpp
ServidorGuardado* buscar_guardado(Guardados& guardados, const red::Direccion& direccion,
                                  const cifrado::Huella::Bytes& huella) {
  const red::Direccion buscada = red::normalizada(direccion);
  const auto encontrado =
      std::find_if(guardados.servidores.begin(), guardados.servidores.end(),
                   [&buscada, &huella](const ServidorGuardado& servidor) {
                     return servidor.direccion == buscada && (!servidor.caminos.relay || conoce_huella(servidor, huella));
                   });
  return encontrado == guardados.servidores.end() ? nullptr : &*encontrado;
}
```

## 4. `recordar` saca todos los que chocan

En `recordar`, el bloque
```cpp
  auto& servidores = guardados.servidores;
  if (ServidorGuardado* anterior = buscar_guardado(guardados, servidor.direccion)) {
    if (servidor.leidos.empty() && anterior->huella == servidor.huella) {
      servidor.leidos = std::move(anterior->leidos);
    }
    servidores.erase(servidores.begin() + (anterior - servidores.data()));
  }
```
pasa a
```cpp
  auto& servidores = guardados.servidores;
  for (auto anterior = servidores.begin(); anterior != servidores.end();) {
    if (!chocan(*anterior, servidor)) {
      ++anterior;
      continue;
    }
    if (servidor.leidos.empty() && anterior->huella == servidor.huella) {
      servidor.leidos = std::move(anterior->leidos);
    }
    anterior = servidores.erase(anterior);
  }
```
El resto de `recordar` (el `insert` al principio y el recorte a `kMaximoServidoresGuardados`) queda igual.

Reglas: sin comentarios; nada de memcpy, strcpy, sprintf ni new/delete; solo funciones que existan en Windows XP; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies includes ni ninguna otra línea.

Si devolvés bloques BUSCAR/FIN, cada BUSCAR lleva líneas enteras (con su sangría), copiadas tal cual del archivo; nunca un pedazo de línea.

# Pedido 66-36b: `src/server/servidor.cpp`, dos cambios chicos que faltaban

Archivo grande que ya existe: cambiá solo esto, con bloques BUSCAR/REEMPLAZAR. No toques nada más.

Ya existen (privadas de `Servidor`, server/servidor.h): `void sin_voz(std::uint32_t id);` (da de baja la voz y avisa al relay) y `void pedir_codigos();`.

## Cambios

1. En la parte que empieza con `  if (restringida(conexion) && conexion.canal != 0) {`, la línea siguiente

```cpp
    voz_->baja(conexion.id);
```

pasa a

```cpp
    sin_voz(conexion.id);
```

(es el único `voz_->baja` que queda en el archivo).

2. En `Servidor::usar_invitacion`, estas dos líneas:

```cpp
        return [this, marca, es_codigo, quien, ip, falta, resultado] {
          std::uint16_t castigo = 0;
```

pasan a:

```cpp
        return [this, marca, es_codigo, quien, ip, falta, resultado] {
          if (resultado.uso == UsoDeInvitacion::usada) {
            pedir_codigos();
          }
          std::uint16_t castigo = 0;
```

## Qué no hacer

- Nada de comentarios. No cambies ninguna otra línea.

# 67-23: programa.cpp prueba el puerto en uso, no manda la red antes de recibirla y no arrastra la prueba (src/client/ui/programa.cpp)

Archivo: `src/client/ui/programa.cpp`. El archivo es grande: devolvé solo los bloques de cambios. Cambiá **solo** lo que dice acá; ninguna otra línea cambia.

Estas líneas están en el archivo tal cual, cada una una sola vez:

```cpp
  void abrir_hostear(PantallaHostear pantalla) {
    config_recibida_ = false;
    if (pedido.red && en_vivo) {
    if (puerto != 0 && hostear_.configurando && sala_ && sesion_ && cliente::esta_andando(carpeta_config_)) {
      upnp_del_servidor_ = de_red->estado.upnp;
  protocolo::EstadoUpnp upnp_del_servidor_ = protocolo::EstadoUpnp::apagado;
```

Contexto: `prueba_red_` es un `cliente::PruebaEnCurso` (miembro, ya existe) con `void parar()` y `std::optional<PruebaDesdeInternet> resultado()`. En `abrir_configuracion()` ya existe la variable local `andando` (un iterador de `mios_`, de `cliente::MiServidorEnDisco`, que tiene `std::uint16_t puerto`); vale `mios_.end()` si el servidor no está andando. `de_red` es un `const protocolo::ConfigDeRedDelServidor*` con `config` (`protocolo::ConfigDeRed`, que tiene `bool solo_con_invitacion`). `hostear_.solo_con_invitacion` es un `bool`. En `probar_red`, `pedido` es un `cliente::PedidoDePrueba` con `std::uint16_t puerto`, y `puerto` es el parámetro `std::uint16_t` de la función.

## Cambios

1. En `void abrir_hostear(PantallaHostear pantalla) {`, las dos primeras líneas pasan a ser:
```cpp
    prueba_red_.parar();
    prueba_red_.resultado();
```
(antes de la línea `    ui::borrar_contrasenas(hostear_);` que ya estaba primera).

2. Justo después de `    config_recibida_ = false;` agregá:
```cpp
    red_recibida_ = false;
    puerto_en_vivo_ = andando != mios_.end() ? andando->puerto : std::uint16_t{0};
```

3. `    if (pedido.red && en_vivo) {` pasa a `    if (pedido.red && en_vivo && red_recibida_) {` (el cuerpo queda igual).

4. Como primera línea dentro de `    if (puerto != 0 && hostear_.configurando && sala_ && sesion_ && cliente::esta_andando(carpeta_config_)) {` agregá:
```cpp
      pedido.puerto = puerto_en_vivo_ != 0 ? puerto_en_vivo_ : puerto;
```

5. Justo después de `      upnp_del_servidor_ = de_red->estado.upnp;` agregá:
```cpp
      red_recibida_ = true;
      hostear_.solo_con_invitacion = de_red->config.solo_con_invitacion;
```

6. Justo después de `  protocolo::EstadoUpnp upnp_del_servidor_ = protocolo::EstadoUpnp::apagado;` agregá dos miembros:
```cpp
  bool red_recibida_ = false;
  std::uint16_t puerto_en_vivo_ = 0;
```

## Reglas
Sin comentarios; nada de memcpy, strcpy, sprintf ni new/delete; textos visibles solo de lang/; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies ninguna otra línea.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión: el estado y los pedidos tienen la forma del contrato» (sirve para compilar todo el programa).

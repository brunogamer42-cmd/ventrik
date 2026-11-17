# Pedido 69-T03: Explorar entra al servidor elegido

Archivo a devolver entero: `src/client/ui/programa.cpp` (está entero en el contexto). Todas las demás líneas exactamente iguales. Es un solo cambio, en `cuadro()`, en el bloque `if (elegido) { ... }` de Explorar.

## Qué pasa hoy
«Conectar» y «Confiar en esta huella» solo llenan `pantalla_.direccion` y `pantalla_.huella` y vuelven a Inicio: no entran, y el servidor no queda guardado.

## Cambio
El bloque actual:

```cpp
      if (elegido) {
        poner(pantalla_.direccion, red::a_texto(elegido->direccion));
        poner(pantalla_.huella, elegido->huella ? cifrado::Huella(*elegido->huella).a_texto() : std::string());
        en_explorar_ = false;
      }
```

pasa a hacer, después de `en_explorar_ = false;`:
- `pantalla_.enlace.fill('\0');`
- si `es_nombre_valido(pantalla_.nombre.data())`, llamar a `entrar_con_formulario();` (método de esta clase, definido más abajo en el mismo archivo; ya entra, guarda el servidor al conectar y, si pide contraseña, vuelve al formulario con el aviso).
Si no hay nombre válido, queda como hoy (en el formulario de Inicio con la dirección y la huella llenas).

## Qué no hacer
- Ningún otro cambio, ni de formato. No tocar `entrar_con_formulario`. Sin comentarios.

## Prueba
`Programa al abrir*` (la misma que usaron los pedidos 69-P19 y 69-P20: comprueba que ventrik.exe compila, enlaza y arranca; no maneja la pantalla Explorar).

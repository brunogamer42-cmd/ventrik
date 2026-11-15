# Pedido 66-22: la primera invitación lleva la huella lenta, en `src/server/crear.cpp`

Archivo: `src/server/crear.cpp`. Solo cambia `guardar_invitacion` (en el namespace anónimo); lo demás queda letra por letra.

Ya existe en server/invitaciones.h (incluido):

```cpp
void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red);
```

## Cambio

En `guardar_invitacion(Base& base, const cifrado::Boveda& boveda, const protocolo::ServidorNuevo& nuevo)`:
- `invitacion` deja de ser `const` (sigue siendo el `std::optional<InvitacionNueva>` que da `invitacion_nueva`);
- si `invitacion` tiene valor, antes de guardarla: `sumar_huella_lenta(*invitacion, nuevo.invitacion->codigo, nuevo.red);`
- después sigue igual: `return invitacion && base.crear_invitacion(*invitacion, ahora);`

## Qué no hacer

- Nada de comentarios. No cambies nada más del archivo.
- Devolvé `src/server/crear.cpp` entero.

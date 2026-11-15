# Pedido 66-82: `src/server/puente_relay_avisos.cpp`, la prueba viaja al anotar y la voz no pasa del tope

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

`HuellaLentaGuardada` ya tiene `prueba` (`std::array<std::uint8_t, protocolo::kBytesPruebaLenta>`) después de `vence_ms`, y `protocolo::RelayAnotarCodigo` tiene `prueba` después de `vence_ms`.

1. En `PuenteRelay::codigos`, `protocolo::RelayAnotarCodigo mensaje{activo.huella_lenta, activo.vence_ms};` pasa a ser `protocolo::RelayAnotarCodigo mensaje{activo.huella_lenta, activo.vence_ms, activo.prueba};`.
2. En `PuenteRelay::alta_de_voz`, el final
```cpp
  if (numeros_por_relay_.size() < kNumerosPorRelay) {
    numeros_por_relay_.insert(numero);
  }
  consulta_->mandar(protocolo::RelayAltaDeVoz{pase, numero});
```
pasa a ser
```cpp
  if (numeros_por_relay_.size() >= kNumerosPorRelay && numeros_por_relay_.count(numero) == 0) {
    return;
  }
  numeros_por_relay_.insert(numero);
  consulta_->mandar(protocolo::RelayAltaDeVoz{pase, numero});
```
Así nunca se avisa al relay un número que el servidor no puede dar de baja después.

Reglas: sin comentarios; no cambies ninguna otra línea.

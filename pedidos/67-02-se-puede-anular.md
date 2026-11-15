# 67-02: `se_puede_anular` (src/client/ui/invitar.h)

Devolvé `src/client/ui/invitar.h` entero, igual que hoy, más una función nueva `inline` dentro de `namespace ventrik::ui`, después de `struct PedidoInvitar`:

```
inline bool se_puede_anular(const protocolo::InvitacionInfo& info, std::uint64_t ahora_ms)
```

Devuelve falso si:
- `info.anulada`;
- está vencida: `info.vence_ms != 0 && info.vence_ms <= ahora_ms`;
- está gastada: `info.usos_maximos != 0 && info.usos >= info.usos_maximos`.

En cualquier otro caso, verdadero. Sin comentarios. No cambies nada más.

Prueba: `tests/prueba_invitar.cpp`, «Invitar gente: solo se puede anular una invitación que sigue andando».

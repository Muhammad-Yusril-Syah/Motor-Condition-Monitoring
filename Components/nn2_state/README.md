# nn2_state component

Shared, mutex-protected `cold_status_t` snapshot and one-shot requests used by the
Cold Chain application. This component expects `nn2_types` to provide
`cold_status_t`, `cold_profile_t`, and `cold_cal_t`.

## Install

Copy this folder into `components/nn2_state/`.

Add `nn2_state` to the `REQUIRES` or `PRIV_REQUIRES` list of components that use
its public header, for example `nn2_app` and later `nn2_wifi`.

## Lock contract

When modifying shared status, always use:

```c
nn2_state_lock();
cold_status_t *st = nn2_state_mut();
st->impact_latched = true;
nn2_state_unlock();
```

Do not retain the pointer returned by `nn2_state_mut()` after unlocking.

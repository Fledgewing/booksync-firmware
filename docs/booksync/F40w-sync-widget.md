# BookSync Sync now widget

The approved 1×1 X4 Pro/Classic card uses one provider projection and one geometry
renderer on the F34 host. It joins the existing visible-page request, charges its
bounded payload once and copies one cached value per publication. X3 neither
installs nor requests it. Saved custom layouts and unknown records survive.

The card dispatches only the existing neutral `Intent::Sync`. Refresh is never a
substitute. Production uses the existing neutral account sync capability/status
and shows **Not connected yet** until the live F46c owner is ready. It does not
connect, fetch, invent a saved timestamp or claim remote delivery. The normalized
projection can display an owner/epoch-verified saved check and its actual age;
that evidence must come from the live integration. The composition root currently
supplies no such result. A successful check is distinct from acknowledgment of
any individual durable write.

Known zero age differs from an absent check. Missing clock retains a saved result
without a guessed age. Wrong owner/epoch, impossible/future dates and malformed
payloads cannot donate freshness. Source off, unsupported, stale and oversized
states stay distinct. Stale keeps the actual face and age label. Retry requests
only another cached batch, without dispatching Sync or affecting sibling cards.
The explicit action has a 50 px target; Classic's focus and footer say Sync now.
The small fixed payload and drawing require no new heap, task, store or writer.

Independent cases cover all states on both profiles, known/zero/missing/future
age, clock uncertainty, account A→B→A, exact Sync dispatch, action geometry,
oversize/retry/sibling isolation, one batch/copy and X3 layout refusal. Simulator
scenes exercise native fonts and an actual Pro touch or Classic Select dispatch.

Maintainer hardware verification: add the 1×1 card on Pro and Classic, confirm
Not connected yet before F46c and no automatic network activity. After live-owner
integration, compare an actual saved check with a new unsynced account; test zero
age, unknown clock, stale and future-clock correction, offline, Retry and Back.
Touch only the action target; use Previous/Next/Select on Classic and confirm the
intent remains Sync. Verify sibling cards and native reader resume are unchanged.
No cache reset is needed. Agents do not access devices or serial ports.

Compact typography follows the approval: 15-pixel bold sans heading, 31-pixel bold elapsed value, 14-pixel suffix, 10-pixel check line and 12-pixel inline Sync now action. Nineteen focused tests include error text and Retry separation at 220×104.

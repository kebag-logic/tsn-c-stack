# Requirements

These requirements describe this import, not complete device certification.
The cited editions are [IEEE 1722.1-2021](https://standards.ieee.org/ieee/1722.1/6670/), [Milan v1.2](https://avnu.org/resource/milan-specification/) and [IEEE 1722-2016](https://standards.ieee.org/ieee/1722/5979/).
Clause labels refer to those editions. No standards text is reproduced.
Local port rules are identified as local requirements.
See [deviations](DEVIATIONS.md) and the generated [traceability matrix](TRACEABILITY.md).

The imported requirements below trace to the [requirements-port assignment](https://github.com/kebag-logic/tsn-c-stack/issues/14#issuecomment-6080704899).
The source snapshot is [milan-fpga dev at 5603c353](https://github.com/kebag-logic/milan-fpga/commit/5603c353137e90c1fa95429f6d00ef7a2298d9ee).
Its [FR/NFR register](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md),
[product contract](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md),
[memory decision](https://github.com/kebag-logic/milan-fpga/issues/665#issuecomment-5992455815) and
[testing decision](https://github.com/kebag-logic/milan-fpga/issues/665#issuecomment-6008744385) are the origin authorities.
The first table retains the import baseline. The generated tables add local issue requirements and narrower, individually traced source obligations.
Build, memory and testing policies are local decisions. They have source links rather than invented standard clauses.

| ID | Required behavior | Clause |
|---|---|---|
| ADP-01 | Encode entity fields. Reject wrong EtherType, subtype, message nibble or target, nonzero AVTP version and frames shorter than 82 bytes. A control_data_length below 56 is discarded; a longer PDU is read by its first 56 octets. Count each refusal in discarded without other state changes or port calls. | [IEEE 1722.1-2021 6.2.2, Figure 6-1, 6.2.2.3, 6.2.2.6 and 6.2.7.1.3](https://standards.ieee.org/ieee/1722.1/6670/); [IEEE 1722-2016 4.4.3.4 and 4.4.5.4](https://standards.ieee.org/ieee/1722/5979/); [Milan v1.2 5.6.3.1 and Table 5.50](https://avnu.org/resource/milan-specification/) |
| ADP-02 | Follow advertise, discover, link, grandmaster and shutdown transitions. Draw each delay uniformly from a sequence of 2^32 - 1 states. Seed it with one fresh sample on each transition out of DOWN (a startup with the link up, a LINK_UP from DOWN) and at no duplicate or disabled LINK_UP: the sum of the MAC address and the local clock, mixed with the entity ID, the interface and the earlier state. | [Milan v1.2 5.6.3.5, Table 5.51](https://avnu.org/resource/milan-specification/); [IEEE 1722.1-2021 6.2.2.15 and 6.2.4.2.2](https://standards.ieee.org/ieee/1722.1/6670/) |
| ADP-03 | Keep refused departures ordered before an advertisement. Bound storage and count coalescing. | [IEEE 1722.1-2021 6.2.5.2.2](https://standards.ieee.org/ieee/1722.1/6670/); [Milan v1.2 5.6.3.5.8 and 5.6.3.5.11](https://avnu.org/resource/milan-specification/); [Local transport contract](PORTING.md) |
| PORT-01 | Serialize input. Refuse synchronous callback re-entry. Preserve state on refusal. | [Local port contract supporting Milan v1.2 5.5.3.5 and 5.6.3.5](https://avnu.org/resource/milan-specification/); [IEEE 1722-2016 B.3](https://standards.ieee.org/ieee/1722/5979/) |
| ACMP-01 | Refuse configurations outside static capacities and initialize without port access. | [Local capacity contract supporting Milan v1.2 5.5.3.5.1](https://avnu.org/resource/milan-specification/) |
| ACMP-02 | Parse and build the Milan ACMP format, status codes and flags. Ignore foreign input. | [IEEE 1722.1-2021 8.2.1](https://standards.ieee.org/ieee/1722.1/6670/); [Milan v1.2 5.5.2.2 and 5.5.3.1](https://avnu.org/resource/milan-specification/) |
| ACMP-03 | Bind, unbind and report each sink with lock checks and response-before-change ordering. | [Milan v1.2 5.5.2.4, 5.5.2.5 and 5.5.3.5, Tables 5.30 and 5.32](https://avnu.org/resource/milan-specification/) |
| ACMP-04 | Probe the bound talker, match responses, retry and consume reservation feedback. | [Milan v1.2 5.5.3.5, Tables 5.29 and 5.30](https://avnu.org/resource/milan-specification/) |
| ACMP-05 | Use the specified command timeout. Start probe deadlines after accepted sends. Keep the earliest per-interface timer across wrap. | [Milan v1.2 5.5.2.3, 5.5.3.5.3 and 5.5.3.5.16, Table 5.26](https://avnu.org/resource/milan-specification/); [Local timer and accepted-send contract](PORTING.md) |
| ACMP-06 | Discover bound talkers by interface and grandmaster. Handle departure, index changes and aging. | [Milan v1.2 5.6.4.1 and 5.6.4.5, Table 5.54](https://avnu.org/resource/milan-specification/); [IEEE 1722.1-2021 6.2.2.5](https://standards.ieee.org/ieee/1722.1/6670/) |
| ACMP-07 | Restore and latch bindings for fast connect without a storage-device dependency. | [Milan v1.2 5.5.3.5.2 and 5.5.2.4](https://avnu.org/resource/milan-specification/); [Local binding-record format](PORTING.md) |
| ACMP-08 | Answer talker commands from live source state with the prescribed flags. | [Milan v1.2 5.5.4](https://avnu.org/resource/milan-specification/); [IEEE 1722.1-2021 8.2.1](https://standards.ieee.org/ieee/1722.1/6670/) |
| ACMP-09 | Queue bounded responses and delay notifications until their responses are accepted. | [Milan v1.2 5.5.3.5](https://avnu.org/resource/milan-specification/); [Local transport and port work budgets](PORTING.md) |
| MAAP-01 | Validate frame fields, destination, lengths and supported version behavior. Refuse a group source address; accept every other, the all-zero one included. | [IEEE 1722-2016 B.2, especially B.2.3](https://standards.ieee.org/ieee/1722/5979/) |
| MAAP-02 | Reserve valid ranges using three probe retransmissions and randomized timer intervals. Supply the range held at a link loss again when the link returns; draw a new one only after a conflict or without one. | [IEEE 1722-2016 B.3.3, B.3.6.1 and B.4, Table B.7 note a, Tables B.8 and B.9](https://standards.ieee.org/ieee/1722/5979/) |
| MAAP-03 | Resolve full-width range conflicts and priority. Defend the exact intersection. | [IEEE 1722-2016 B.3, Table B.7](https://standards.ieee.org/ieee/1722/5979/); [Milan v1.2 4.3.5.1](https://avnu.org/resource/milan-specification/) |
| MAAP-04 | Withdraw on loss and publish allocation only after accepted ANNOUNCE. Bound pending work. | [IEEE 1722-2016 B.3, Table B.7](https://standards.ieee.org/ieee/1722/5979/); [Local transport contract](PORTING.md) |

## ACMP expiries in one call

ACMP-15 originates from [issue #61](https://github.com/kebag-logic/tsn-c-stack/issues/61).
A call of `acmp_timer_expired` serves a fixed number of due timers, so its actions, a probe or a change of state, do not grow with the sinks that fall due together. It still scans every sink to choose each timer.
The timers left keep their deadlines, and the port gets the oldest of them again, past or not.
The [port contract](PORTING.md#acmp-expiries-in-one-call) gives the order, the count and what a port must do with a past deadline.
Both Linux and bare-metal RV32 are required.

| ID | Required behavior | Clause |
|---|---|---|
| ACMP-15 | In one `acmp_timer_expired` call serve at most `ACMP_EXPIRIES_PER_CALL` due timers: while a slot is free, held probes of any interface, or the due discovery of such a probe's sink in its stead, and other timers of that interface only, the sink with the longest overdue timer first, and at that sink a due discovery before its connection timer; leave every other due timer with its state and deadline and give the port the oldest deadline left, so that the following calls serve the rest, at most `ACMP_EXPIRIES_PER_CALL` in each. Pass over a due probe that finds no owed slot left for it, whichever interface took them, and count no expiry for it: it takes a number, its sink's timeouts wait with it, and the port is asked again 1 ms later. While a slot is free, serve the held probes of every interface before any other timer, the lowest number first. Holding generates no new timeout, and the last status remains visible. | [Local expiry contract](PORTING.md#acmp-expiries-in-one-call); [Milan v1.2 5.5.3.5 and 5.6.4.5.4](https://avnu.org/resource/milan-specification/) |

## ACMP binding saved before its response

ACMP-14 originates from [ti-sitara-am65x-bsp issue 63](https://github.com/kebag-logic/ti-sitara-am65x-bsp/issues/63).
A BIND_RX or UNBIND_RX that changes a sink's saved binding asks the port to persist it before its response is offered.
Before each new frame, after the publication, the core persists each marked sink whose saved record moved.
Completion still persists what an entry that sends no frame changed. The binding counts as saved once
`env->persist` returns: the port either writes the record durably before returning, or holds the response frame until
its store reports the write.
The [port contract](PORTING.md#acmp-callbacks-and-public-fields) gives the order of the calls.
Both Linux and bare-metal RV32 are required.

| ID | Required behavior | Clause |
|---|---|---|
| ACMP-14 | Before each new frame, after publication, persist each sink whose saved binding record moved, comparing only the sinks an entry marked for it, so a BIND_RX's or UNBIND_RX's changed binding is persisted before its response is offered; at entry completion persist what remains. | [Milan v1.2 5.5.3.5.3 and 5.5.3.5.5](https://avnu.org/resource/milan-specification/); [Local persistence contract](PORTING.md#acmp-callbacks-and-public-fields) |

## ACMP changed-sink walk

ACMP-13 originates from [issue #32](https://github.com/kebag-logic/tsn-c-stack/issues/32).
At entry completion the core walks only the sinks the entry changed. Each entry marks a sink before the next walk
reads it: before it changes the sink's binding, state, timers or owed changes, and, for `acmp_restore_binding` and
`acmp_restore_rollback`, right after the reset. An expiry marks its interface; completion clears every mark.
Publication, timer arming, admission, persistence and change reports keep the calls of a walk over every sink,
in its order and with its arguments. The [port contract](PORTING.md#acmp-changed-sink-walk) gives what each entry walks.
Both Linux and bare-metal RV32 are required.

| ID | Required behavior | Clause |
|---|---|---|
| ACMP-13 | At entry completion, and before each new frame, publish, re-arm, admit, persist and report only the sinks the entry changed, and the timers of their interfaces and of an expired one, making the calls a walk over every sink makes, in its order and with its arguments. | [Local changed-sink walk contract](PORTING.md#acmp-changed-sink-walk); [Milan v1.2 5.5.3.5](https://avnu.org/resource/milan-specification/) |

## ACMP owed bound

ACMP-12 originates from [issue #26](https://github.com/kebag-logic/tsn-c-stack/issues/26).
The core owes at most `ACMP_OWED_MAX` frames. A command it cannot owe is declined to the port
unchanged and is served when the port delivers it again after room returns, with its specified response.
A BIND_RX waits for two free owed slots, so its response and the first PROBE_TX of its binding are both owed and no probe is lost.
While it waits with one slot free, or every slot is owed, timer probes of any sink are held, never lost, so they cannot delay it; no other expiry is held.
A command kept behind others leaves one pass later for each frame they owe; the port contract gives the whole bound and the egress-hold budget.
The [port contract](PORTING.md#acmp-owed-bound) defines the decline, the redelivery order and the readiness query.
Authority: [IEEE 1722.1-2021 8.2.4 and 8.2.5, Tables 8-1 and 8-3](https://standards.ieee.org/ieee/1722.1/6670/)
and [Milan v1.2 5.5.2.3, 5.5.3.5 and 5.5.4, Table 5.26](https://avnu.org/resource/milan-specification/).
Both Linux and bare-metal RV32 are required.

| ID | Required behavior | Clause |
|---|---|---|
| ACMP-12 | Answer every received command: with all `ACMP_OWED_MAX` frames owed, decline each command addressed to this entity, and each BIND_RX while fewer than two owed slots are free, to the caller before any state change or port call, and serve it when delivered again; while every slot is owed, or a BIND_RX declined with one slot free waits for the next accepted owed frame, hold each timer probe, and no other expiry, instead of owing it, and never lose a held probe; take every other frame. | [IEEE 1722.1-2021 8.2.4 and 8.2.5, Tables 8-1 and 8-3](https://standards.ieee.org/ieee/1722.1/6670/); [Milan v1.2 5.5.2.3, 5.5.3.5 and 5.5.4, Table 5.26](https://avnu.org/resource/milan-specification/); [Local decline and redelivery contract](PORTING.md#acmp-owed-bound) |

## ACMP DA freshness

ACMP-11 originates from [issue #24](https://github.com/kebag-logic/tsn-c-stack/issues/24).
Each source declares only with a valid destination and either an answered probe
younger than its configured 15000 ms interval or a registered Listener.
The [port contract](PORTING.md#acmp-da-freshness) defines response acceptance,
source and interface isolation, the half-open window and clock wrap.
Authority: [Milan v1.2 4.3.3.1](https://avnu.org/resource/milan-specification/).
Both Linux and bare-metal RV32 are required.

| ID | Required behavior | Clause |
|---|---|---|
| ACMP-11 | Declare per source only with a valid destination and either a fresh answered probe or a registered Listener. Use the configured interval and wrapping clock; preserve interface and source isolation. | [Milan v1.2 4.3.3.1](https://avnu.org/resource/milan-specification/); [Local answer acceptance and Listener input contract](PORTING.md#acmp-da-freshness) |

## ACMP publish port

ACMP-10 originates from [issue #21](https://github.com/kebag-logic/tsn-c-stack/issues/21)
and milan-fpga F-INT at [09c7231e](https://github.com/kebag-logic/milan-fpga/tree/09c7231eca343607c97c0d66abebb2553688712c/sw/firmware/ctrl/acmp),
commits [5a50b2045](https://github.com/kebag-logic/milan-fpga/commit/5a50b2045427313527197eb22cd0f8276ef4b015)
and [7c583daac](https://github.com/kebag-logic/milan-fpga/commit/7c583daace3a459bcf462deaf58acefee21cd41b).
This addition postdates the 5603c353 import baseline.

| ID | Required behavior | Clause |
|---|---|---|
| ACMP-10 | Publish each changed bound, started and settled stream-ID triple before new frames and first at entry completion; preserve the publication cache across restore/reset and refuse callback re-entry. | [Local published-before-promised contract](PORTING.md#acmp-callbacks-and-public-fields); [Milan v1.2 5.3.8.7, 5.5.3.5.18 step 4 and 5.5.3.5.36 step 1](https://avnu.org/resource/milan-specification/); [IEEE 1722.1-2021 7.4.35 and 7.4.36](https://standards.ieee.org/ieee/1722.1/6670/) |

## ADP input validation

ADP-01 applies before target parsing in every receive state, including disabled input.
Each refused frame increments `discarded` once. Other core storage and all port callbacks remain unchanged.

| Refused input | Authority |
|---|---|
| AVTP version 1 through 7 | [IEEE 1722.1-2021 6.2.2.3](https://standards.ieee.org/ieee/1722.1/6670/); [IEEE 1722-2016 4.4.3.4](https://standards.ieee.org/ieee/1722/5979/) |
| Fewer than 82 bytes, including the 14-byte untagged Ethernet header and 68-byte ADPDU | [IEEE 1722.1-2021 Figure 6-1 and 6.2.2.6](https://standards.ieee.org/ieee/1722.1/6670/) |
| Any 11-bit `control_data_length` below 56, including zero | [IEEE 1722.1-2021 6.2.2.6](https://standards.ieee.org/ieee/1722.1/6670/); [IEEE 1722-2016 4.4.5.4](https://standards.ieee.org/ieee/1722/5979/) |

A `control_data_length` above 56 is no reason to refuse a frame. The core reads the first 56 octets after `entity_id` and ignores the rest, whether or not the buffer holds them; the 82-byte minimum still applies.
[IEEE 1722.1-2021 6.2.2.6](https://standards.ieee.org/ieee/1722.1/6670/) fixes the value a sender writes, and the core always sends 56.
On receipt [6.2.7.1.3](https://standards.ieee.org/ieee/1722.1/6670/) sets no length condition on an ENTITY_DISCOVER, [IEEE 1722-2016 4.4.5.4](https://standards.ieee.org/ieee/1722/5979/) defines the field as a payload length, and
[Milan v1.2 5.6.3.1 and Table 5.50](https://avnu.org/resource/milan-specification/) discard an ENTITY_DISCOVER only for an `entity_id` that is neither zero nor the local entity.

A complete valid discovery for zero or the local entity enters DELAY from WAITING.
Other states preserve their timers and pending output under [Milan v1.2 5.6.3.1 and Table 5.51](https://avnu.org/resource/milan-specification/).
Trailing buffer bytes are permitted. The adapter supplies the actual readable length and untagged layout.
The [hosted input controls](../tests/test_adp.cpp) and [RV32 smoke checks](../examples/rv32/smoke.c) cover these rules.
The [porting contract](PORTING.md#adp-input-validation) retains framing and interface duties.
This resolves the inherited input deviation under the [issue 3 assignment](https://github.com/kebag-logic/tsn-c-stack/issues/3#issuecomment-6085285119).
[Issue 37](https://github.com/kebag-logic/tsn-c-stack/issues/37) replaced the exact-length rule of issue 3: a value above 56 is read by its first 56 octets.

## Clause checks

[Milan v1.2 5.5.2.3 and Table 5.26](https://avnu.org/resource/milan-specification/) support ACMP-05's command timeout value.
Accepted-send timing and wrap handling also follow the linked local port contract.
[Milan v1.2 4.3.5.1](https://avnu.org/resource/milan-specification/) requires MAAP and explicitly discusses full-width conflict comparisons.
It supports MAAP-03 alongside [IEEE 1722-2016 Table B.7](https://standards.ieee.org/ieee/1722/5979/).
Both Milan references were checked against the v1.2 text.

## Port boundary and target limits

Each imported requirement is restated for a portable library.
The [porting guide](PORTING.md) owns identity, durable storage, reservation integration and service measurement.
Those obligations apply on both Linux and bare-metal RV32.
They are not established by a successful library build.
In particular, neither target's test suite proves the 10 ms service bound, wire deadlines, cold-power persistence or complete recovery counters.
The integration must supply that evidence before claiming those requirements are met.
No core behavior change is needed for this mapping.
The [ADP input validation](#adp-input-validation) is enforced by the core on both targets.

The unnumbered [product ownership and protocol table](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#1-product-ownership) has this disposition:

| Source subject | Disposition | Local boundary and reason |
|---|---|---|
| Boot, identity and saved state | Port obligation | [Entity configuration](PORTING.md#entity-configuration) and [persistence](PORTING.md#persistence-and-startup). Device boot and diagnostics stay with the application. |
| Per-function placement and one owner | Split | [Dispatch](PORTING.md#ownership-and-dispatch) retains one owner. Hardware placement switches, default-image selection and release acceptance are excluded. |
| gPTP, PHC, framing, timestamps and media | Excluded | No time or media implementation is imported. The [callback contracts](PORTING.md) consume transport and grandmaster data. |
| ADP ingress tuple and identity | Port obligation | Use the [input contract](PORTING.md#adp-input-validation) and [ACMP admission callback](PORTING.md#acmp-callbacks-and-public-fields). The platform filter implementation is excluded. |
| ACMP ingress tuple and identity | Port obligation | The [frame contract](PORTING.md#frames-and-buffers) supplies untagged frames on the correct interface. The core still checks its own entity targets. Hardware token buckets are excluded. |
| MAAP ingress tuple and identity | Port obligation | Follow the [MAAP callback contract](PORTING.md#maap-callbacks-and-public-fields). Its receiver tests cover multicast and DEFEND destination rules. Hardware filtering is excluded. |
| AECP ingress | Excluded | There is no AECP core here. |
| MSRP and MVRP ingress | Port obligation | The [external reservation component](PORTING.md#reservation-and-datapath) owns these frames. This library has no MRP codec. |
| Filter mismatch counters and token buckets | Excluded | These are platform ingress properties. They do not become new counters in the cores. |

The source [service budget and hooks](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#341-control-service-budget-and-normative-timing)
become the [service measurement contract](PORTING.md#service-measurement).
H-ADP, H-DISC, H-ACMP and H-MAAP retain their event and completion boundaries there.
H-SRP applies only to the external reservation component.
H-AECP, H-NOTIFY and H-COUNTERS are excluded because the corresponding responders are outside this library.
Platform filter, bus-adapter and audio-load checks remain integration duties.

The [source map](requirement-origins.json) and [requirement records](requirements.json) drive the following tables.
Run `python3 scripts/traceability.py --write` after changing either file.
The [traceability gate](../scripts/traceability.py) checks the complete pinned inventory, origins, both targets, linked clauses and verification reasons.
It refuses missing tests for tested requirements. It also refuses undocumented inspection and port exemptions.

<!-- requirements-port:start -->

## Local requirements

These requirements originate in repository issues. Each applies to Linux and bare-metal RV32.

| ID | Origin | Required behavior | Authority | Verification |
|---|---|---|---|---|
| <a id="entity-01"></a>ENTITY-01 | [tsn-c-stack issue 2](https://github.com/kebag-logic/tsn-c-stack/issues/2) | Generate consistent const configuration from versioned YAML. Validate and regenerate examples. Exercise each core on both targets. | [IEEE 1722.1-2021 6.2.2, 7.2.1, 7.2.6 and 7.2.8](https://standards.ieee.org/ieee/1722.1/6670/); [Milan v1.2 5.6.2](https://avnu.org/resource/milan-specification/); [IEEE 1722-2016 B.3.2 and B.4](https://standards.ieee.org/ieee/1722/5979/); [Entity schema 1.0.0 and host validation controls](ENTITY_YAML.md) | Tested through the linked declarations. |

## Imported requirements

Every row applies to Linux and bare-metal RV32. Port obligations require integration evidence on each target.
Inspection rows name build or source evidence. Protocol tests run on Linux; RV32 executes the documented smoke subset.
The [traceability matrix](TRACEABILITY.md) names every supporting test.

| ID | Origin | Portable requirement | Authority | Verification |
|---|---|---|---|---|
| <a id="mfdisc-01"></a>MFDISC-01 | [milan-fpga FR-DISC-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L187) | Advertise with the Milan schedule and valid_time 10. Advance available_index after an accepted advertisement. Initialization and departure reset the next advertisement index under [DEV-02](DEVIATIONS.md). | [IEEE 1722.1-2021 6.2.2.5 and 6.2.2.15](https://standards.ieee.org/ieee/1722.1/6670/); [Milan v1.2 5.6.2 and 5.6.3.5](https://avnu.org/resource/milan-specification/) | Tested through the linked declarations. |
| <a id="mfdisc-02"></a>MFDISC-02 | [milan-fpga FR-DISC-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L188) | Handle global and own-entity discovery through the advertiser state machine. Ignore a foreign target. Preserve an already running delay. | [IEEE 1722.1-2021 6.2.2.4 and 6.2.2.7](https://standards.ieee.org/ieee/1722.1/6670/); [Milan v1.2 5.6.3.5 and Table 5.51](https://avnu.org/resource/milan-specification/) | Tested through the linked declarations. |
| <a id="mfdisc-03"></a>MFDISC-03 | [milan-fpga FR-DISC-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L189) | Queue departure on shutdown from an active state. On link down, stop advertising and enter DOWN. Preserve shutdown departures across a restart. | [Milan v1.2 5.6.3.5.6, 5.6.3.5.8, 5.6.3.5.10 and 5.6.3.5.11](https://avnu.org/resource/milan-specification/) | Tested through the linked declarations. |
| <a id="mfdisc-04"></a>MFDISC-04 | [milan-fpga FR-DISC-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L190) | Encode the supplied identity, capabilities, independent stream counts, Identify index and interface. Sample the current grandmaster and domain through the port. | [IEEE 1722.1-2021 6.2.2.7 through 6.2.2.20](https://standards.ieee.org/ieee/1722.1/6670/); [Milan v1.2 5.6.2](https://avnu.org/resource/milan-specification/) | Tested through the linked declarations. |
| <a id="mfentity-01"></a>MFENTITY-01 | [milan-fpga FR-DISC-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L190) | Supply advertisement configuration consistent with the entity descriptors. Supply the current per-interface grandmaster and domain. | [IEEE 1722.1-2021 6.2.2.7 through 6.2.2.20](https://standards.ieee.org/ieee/1722.1/6670/); [Milan v1.2 5.6.2](https://avnu.org/resource/milan-specification/) | port obligation: The library encodes caller data. It has no descriptor store or gPTP implementation. [Entity configuration contract](PORTING.md#entity-configuration) |
| <a id="mfentity-02"></a>MFENTITY-02 | [milan-fpga FR-DISC-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L191) | Provide one stable EUI-64 entity identity derived from the selected interface MAC. Retain it across restarts and use it consistently in ADP and ACMP. | [IEEE 1722.1-2021 6.2.2.7](https://standards.ieee.org/ieee/1722.1/6670/) | port obligation: MAC derivation and restart stability are source product policy. IEEE permits MAC derivation; the core accepts a caller-supplied identifier. [Entity identity contract](PORTING.md#entity-configuration) |
| <a id="mfentity-03"></a>MFENTITY-03 | [milan-fpga NFR-SEC-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L470) | Supply entity_capabilities with AEM_AUTHENTICATION_REQUIRED cleared. The application owns safe handling of unauthenticated control requests. | [IEEE 1722.1-2021 6.2.2.9 and Table 6-2](https://standards.ieee.org/ieee/1722.1/6670/) | port obligation: The no-required-authentication policy comes from the source product. ADP encodes caller capabilities. The library implements neither AECP authentication nor application authorization. [Entity configuration contract](PORTING.md#entity-configuration) |
| <a id="mfconn-01"></a>MFCONN-01 | [milan-fpga FR-CONN-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L215) | Serve Milan listener bind, unbind and state commands. Serve talker probe and state commands with their status and flag rules. | [IEEE 1722.1-2021 8.2.1](https://standards.ieee.org/ieee/1722.1/6670/); [Milan v1.2 5.5.2.1 through 5.5.2.5, 5.5.3 and 5.5.4](https://avnu.org/resource/milan-specification/) | Tested through the linked declarations. |
| <a id="mfconn-02"></a>MFCONN-02 | [milan-fpga FR-CONN-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L216) | Apply accepted connection and reservation state to the stream transport. Configure its VLAN, priority and any queue or shaper before enabling media. | [Milan v1.2 4.3.3.2 and 5.5.3.5.18](https://avnu.org/resource/milan-specification/) | port obligation: This library owns no media queues or shaper. Their programming depends on the selected transport. [Reservation and datapath contract](PORTING.md#reservation-and-datapath) |
| <a id="mfconn-03"></a>MFCONN-03 | [milan-fpga FR-CONN-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L217) | Restore saved bindings before opening transport. Admit restored talkers and resume discovery and probing without controller repair. Retain the binding during peer loss. | [Milan v1.2 5.5.2.6, 5.5.3.5.2 and 5.6.4.5](https://avnu.org/resource/milan-specification/) | Tested through the linked declarations. |
| <a id="mfconn-04"></a>MFCONN-04 | [milan-fpga FR-CONN-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L218) | Persist complete binding records and started state. Validate and restore them before acmp_open. Roll back the entire restore if the store rejects the transaction. | [Milan v1.2 5.3.8.2, 5.3.8.3, 5.3.8.7 and 5.5.3.5.2](https://avnu.org/resource/milan-specification/) | port obligation: The record codec and rollback are tested. Durable writes, power loss and boot ordering need an external store. [Persistence contract](PORTING.md#persistence-and-startup); [Binding tests](../tests/test_acmp.cpp) |
| <a id="mfmaap-01"></a>MFMAAP-01 | [milan-fpga FR-MAAP-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L223) | Allocate multicast destination ranges with PROBE and ANNOUNCE. Resolve conflicts and DEFEND the overlapping range. Withdraw validity when the range is lost. | [IEEE 1722-2016 B.2, B.3 and B.4, Tables B.7 and B.8](https://standards.ieee.org/ieee/1722/5979/); [Milan v1.2 4.3.5.1](https://avnu.org/resource/milan-specification/) | Tested through the linked declarations. |
| <a id="mfmaap-02"></a>MFMAAP-02 | [milan-fpga FR-MAAP-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L223) | Use stream destinations only while the MAAP range is valid. Withdraw affected destinations on allocation loss and publish current validity to the talker view. | [IEEE 1722-2016 B.3.2, Table B.7](https://standards.ieee.org/ieee/1722/5979/); [Milan v1.2 4.3.5.1 and 5.5.4.1](https://avnu.org/resource/milan-specification/) | port obligation: The range callback reports allocation. The application assigns addresses to streams and owns media use. [Reservation and datapath contract](PORTING.md#reservation-and-datapath) |
| <a id="mfsrp-01"></a>MFSRP-01 | [milan-fpga FR-SRP-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L224) | Request reservation through env->srp after a successful probe. Withdraw it when settlement ends. Consume registration, withdrawal and kind changes through serialized feedback. | [Milan v1.2 5.5.3.5.18, 5.5.3.5.36 and Tables 5.23, 5.29 and 5.30](https://avnu.org/resource/milan-specification/) | Tested through the linked declarations. |
| <a id="mfsrp-02"></a>MFSRP-02 | [milan-fpga FR-SRP-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L224) | Connect the reservation callbacks to lwSRP. Maintain MSRP declarations and admission per stream and interface. Deliver ordered feedback outside callbacks. | [Milan v1.2 4.2.7.2, 4.3.3 and 5.5.2.7](https://avnu.org/resource/milan-specification/) | port obligation: MSRP and bandwidth admission are outside the three cores. The selected SRP component is lwSRP. [Reservation contract](PORTING.md#reservation-and-datapath); [SRP component](https://github.com/kebag-logic/lwSRP) |
| <a id="mfsrp-03"></a>MFSRP-03 | [milan-fpga FR-SRP-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L225) | Register the stream VLAN through the external MVRP port. Keep each reservation and its VLAN associated with the correct interface. | [Milan v1.2 4.2.7.3, 4.3.2 and 4.4.1](https://avnu.org/resource/milan-specification/) | port obligation: ACMP exposes the VLAN in stream parameters. MVRP runs in lwSRP, outside this library. [Reservation contract](PORTING.md#reservation-and-datapath) |
| <a id="mfsrp-04"></a>MFSRP-04 | [milan-fpga FR-SRP-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L226) | Gate media transmission on actual reservation admission. Apply the reserved rate to any installed shaper. Withdraw permission when admission is lost. | [Milan v1.2 4.3.3.2 and 5.5.2.7](https://avnu.org/resource/milan-specification/) | port obligation: Added beside the proposed SRP rows because reservation enforcement shares the datapath boundary. No shaper is supplied. [Reservation contract](PORTING.md#reservation-and-datapath) |
| <a id="mfowner-01"></a>MFOWNER-01 | [milan-fpga NFR-SCOUT-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L322) | Assign each protocol instance one state owner. Serialize frames, timer expiry, link and grandmaster events through its port. Keep other protocol and transport ownership external. | [Milan v1.2 5.5.3.5 and 5.6.3.5](https://avnu.org/resource/milan-specification/); [IEEE 1722-2016 B.3](https://standards.ieee.org/ieee/1722/5979/) | port obligation: Single ownership is portable. Placement switches and platform ingress hardware are excluded parts of the source row. [Dispatch contract](PORTING.md#ownership-and-dispatch) |
| <a id="mfservice-01"></a>MFSERVICE-01 | [milan-fpga NFR-SCOUT-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L323) | Budget at most 10 ms of total service per ADP, listener-discovery, ACMP or MAAP action. Include queueing, callbacks and refused sends. Account for only normative waiting time separately. | [Milan v1.2 5.5.2.3, 5.6.3.5 and 5.6.4.5](https://avnu.org/resource/milan-specification/); [IEEE 1722-2016 B.3.4](https://standards.ieee.org/ieee/1722/5979/) | port obligation: Ten milliseconds is project policy, proposed in the source register. Execution time depends on the scheduler and transport; no target timing is claimed. [Service measurement contract](PORTING.md#service-measurement) |
| <a id="mflatency-01"></a>MFLATENCY-01 | [milan-fpga NFR-LAT-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L300) | Meet the Milan 200 ms ACMP transaction timeout with positive measured margin. Include ingress, service, egress and the network allowance. | [Milan v1.2 5.5.2.3 and Table 5.26](https://avnu.org/resource/milan-specification/) | port obligation: Added because the source latency row also applies to ACMP. The core timer tests do not establish a wire deadline. AECP timing is excluded. [Service measurement contract](PORTING.md#service-measurement) |
| <a id="mfrecovery-01"></a>MFRECOVERY-01 | [milan-fpga NFR-REL-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L465) | Recover core advertisement, discovery, probing and address allocation after delivered link, grandmaster and peer-loss events. After a link loss, probe the address range held at the loss again before drawing another. Keep bound sinks eligible to reconnect without core reinitialization. | [Milan v1.2 5.5.3.5, 5.6.3.5 and 5.6.4.5](https://avnu.org/resource/milan-specification/); [IEEE 1722-2016 B.3.2, Table B.7](https://standards.ieee.org/ieee/1722/5979/) | Tested through the linked declarations. |
| <a id="mfrecovery-02"></a>MFRECOVERY-02 | [milan-fpga NFR-REL-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L465) | Detect and deliver link, grandmaster and peer-loss events. Count each event and its recovery outcome. Preserve service failures in diagnostics while recovery proceeds. | [Milan v1.2 5.6.3.5 and 5.6.4.5](https://avnu.org/resource/milan-specification/); [IEEE 1722-2016 B.3.2](https://standards.ieee.org/ieee/1722/5979/) | port obligation: The cores expose selected counters, not a complete recovery event ledger. Media recovery and complete event counting belong to the application. [Recovery accounting contract](PORTING.md#recovery-accounting) |
| <a id="mfbuild-01"></a>MFBUILD-01 | [milan-fpga NFR-PORT-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L469) | Build the same C11 core on Linux with GCC and Clang and as freestanding RV32I with the minimal port. Link all core objects without an OS dependency. | [Source portability requirement](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#35-resource-reliability-and-the-rest) | verified by inspection: This is a build property. Hosted dependency audits and Debug and Release RV32 links inspect every core object. [Hosted boundary audit](../scripts/check_boundary.py); [RV32 link and execution gate](../scripts/baremetal.py); [Both target verification](VERIFICATION.md) |
| <a id="mfmemory-01"></a>MFMEMORY-01 | [milan-fpga #665 memory](https://github.com/kebag-logic/milan-fpga/issues/665#issuecomment-5992455815) | Use caller-owned instances and fixed arrays sized before execution. Protocol code shall not allocate from the heap or call OS services. | [Mark II memory decision](https://github.com/kebag-logic/milan-fpga/issues/665#issuecomment-5992455815) | verified by inspection: Static arrays are the pools. Source and symbol audits check the cores on both targets; test framework allocation is outside the core contract. [C subset](CODING_STANDARD.md); [Hosted boundary audit](../scripts/check_boundary.py); [RV32 audit](../scripts/baremetal.py) |
| <a id="mfquality-01"></a>MFQUALITY-01 | [milan-fpga #665 testing](https://github.com/kebag-logic/milan-fpga/issues/665#issuecomment-6008744385) | Keep GoogleTest and GMock tests for the portable cores. Require 100% line and branch coverage after documented unreachable exclusions, and a caught named defect for each test. | [Mark II testing decision](https://github.com/kebag-logic/milan-fpga/issues/665#issuecomment-6008744385) | verified by inspection: Coverage and mutation run on Linux for the shared core source. RV32 runs the linked smoke suite. No RV32 coverage denominator is claimed. [Verification gates](VERIFICATION.md); [Coverage exclusions](COVERAGE.md); [Test defects](TESTS.md) |

## Source dispositions

This inventory covers all 68 FR/NFR rows and all 46 numbered product rows at the [source commit](https://github.com/kebag-logic/milan-fpga/commit/5603c353137e90c1fa95429f6d00ef7a2298d9ee).
The two decision labels identify source comments; they are local locators, not upstream requirement IDs.
A ported row can split into tested behavior and port obligations. Excluded parts remain stated in its reason.

| Source | Disposition | Local IDs | Reason or change to proposed mapping |
|---|---|---|---|
| [milan-fpga FR-DISC-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L187) | ported | [MFDISC-01](#mfdisc-01) | Ported schedule and index handling. Transport acceptance remains subject to the existing departure interpretation and service obligation. |
| [milan-fpga FR-DISC-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L188) | ported | [MFDISC-02](#mfdisc-02) | Ported both discovery target forms and the Milan state-dependent delay rule. |
| [milan-fpga FR-DISC-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L189) | ported | [MFDISC-03](#mfdisc-03) | Changed the proposed shutdown/link-down equivalence. [Milan v1.2 5.6.3.5.6 and 5.6.3.5.10](https://avnu.org/resource/milan-specification/) stop timers on link down; 5.6.3.5.8 and 5.6.3.5.11 send departure on shutdown. |
| [milan-fpga FR-DISC-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L190) | ported | [MFDISC-04](#mfdisc-04); [MFENTITY-01](#mfentity-01) | Split encoding from descriptor consistency. Grandmaster identity is live per-interface port data, not a stored ENTITY descriptor field. |
| [milan-fpga FR-DISC-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L191) | port obligation | [MFENTITY-02](#mfentity-02) | Moved identity derivation and stability to the caller. The library has no device identity store. |
| [milan-fpga FR-ENUM-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L196) | excluded | None | AEM descriptors and enumeration are outside the ADP, ACMP and MAAP cores. |
| [milan-fpga FR-ENUM-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L197) | excluded | None | AEM descriptors and enumeration are outside the ADP, ACMP and MAAP cores. |
| [milan-fpga FR-CTRL-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L198) | excluded | None | AECP command handling, locks, notifications and counter serving are outside these cores. ACMP consumes external lock and change callbacks. |
| [milan-fpga FR-CTRL-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L199) | excluded | None | AECP command handling, locks, notifications and counter serving are outside these cores. ACMP consumes external lock and change callbacks. |
| [milan-fpga FR-CTRL-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L200) | excluded | None | AECP command handling, locks, notifications and counter serving are outside these cores. ACMP consumes external lock and change callbacks. |
| [milan-fpga FR-CTRL-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L201) | excluded | None | AECP command handling, locks, notifications and counter serving are outside these cores. ACMP consumes external lock and change callbacks. |
| [milan-fpga FR-CTRL-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L202) | excluded | None | AECP command handling, locks, notifications and counter serving are outside these cores. ACMP consumes external lock and change callbacks. |
| [milan-fpga FR-CTRL-06](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L203) | excluded | None | AECP command handling, locks, notifications and counter serving are outside these cores. ACMP consumes external lock and change callbacks. |
| [milan-fpga FR-MVU-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L208) | excluded | None | The Milan vendor-unique responder and its product feature policy are outside these cores. |
| [milan-fpga FR-MVU-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L209) | excluded | None | The Milan vendor-unique responder and its product feature policy are outside these cores. |
| [milan-fpga FR-MVU-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L210) | excluded | None | The Milan vendor-unique responder and its product feature policy are outside these cores. |
| [milan-fpga FR-CONN-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L215) | ported | [MFCONN-01](#mfconn-01) | Changed legacy CONNECT names to the Milan bind/probe profile under [Milan v1.2 5.5.2.1 and 5.5.2.2](https://avnu.org/resource/milan-specification/). Generic controller sequences are excluded. |
| [milan-fpga FR-CONN-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L216) | port obligation | [MFCONN-02](#mfconn-02) | Datapath programming remains a port obligation, as proposed. |
| [milan-fpga FR-CONN-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L217) | ported | [MFCONN-03](#mfconn-03) | Ported restore, discovery and reprobe. Cold boot and real link delivery remain integration duties. |
| [milan-fpga FR-CONN-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L218) | port obligation | [MFCONN-04](#mfconn-04) | Durable storage remains a port obligation. The existing codec, latch and rollback tests support it. |
| [milan-fpga FR-MAAP-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L223) | ported | [MFMAAP-01](#mfmaap-01); [MFMAAP-02](#mfmaap-02) | Ported allocation and defense. Split downstream destination assignment into a port obligation. |
| [milan-fpga FR-SRP-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L224) | ported | [MFSRP-01](#mfsrp-01); [MFSRP-02](#mfsrp-02) | Split tested ACMP callbacks from external lwSRP declarations and admission. |
| [milan-fpga FR-SRP-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L225) | port obligation | [MFSRP-03](#mfsrp-03) | MVRP belongs to lwSRP and the port; the core exposes stream VLAN parameters. |
| [milan-fpga FR-SRP-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L226) | port obligation | [MFSRP-04](#mfsrp-04) | Added as a port obligation because admission and shaping share the proposed FR-CONN-02 boundary. |
| [milan-fpga FR-CLK-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L250) | excluded | None | gPTP, PHC, timestamps and media-clock recovery belong to the time and media implementation. The port supplies current GM data. |
| [milan-fpga FR-CLK-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L251) | excluded | None | gPTP, PHC, timestamps and media-clock recovery belong to the time and media implementation. The port supplies current GM data. |
| [milan-fpga FR-CLK-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L252) | excluded | None | gPTP, PHC, timestamps and media-clock recovery belong to the time and media implementation. The port supplies current GM data. |
| [milan-fpga FR-CLK-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L253) | excluded | None | gPTP, PHC, timestamps and media-clock recovery belong to the time and media implementation. The port supplies current GM data. |
| [milan-fpga FR-CLK-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L254) | excluded | None | gPTP, PHC, timestamps and media-clock recovery belong to the time and media implementation. The port supplies current GM data. |
| [milan-fpga FR-STR-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L269) | excluded | None | AAF media, audio formats, channel maps and stream counters are outside a control library. |
| [milan-fpga FR-STR-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L270) | excluded | None | AAF media, audio formats, channel maps and stream counters are outside a control library. |
| [milan-fpga FR-STR-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L271) | excluded | None | AAF media, audio formats, channel maps and stream counters are outside a control library. |
| [milan-fpga FR-STR-03a](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L272) | excluded | None | AAF media, audio formats, channel maps and stream counters are outside a control library. |
| [milan-fpga FR-STR-03b](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L273) | excluded | None | AAF media, audio formats, channel maps and stream counters are outside a control library. |
| [milan-fpga FR-STR-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L274) | excluded | None | AAF media, audio formats, channel maps and stream counters are outside a control library. |
| [milan-fpga FR-STR-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L275) | excluded | None | AAF media, audio formats, channel maps and stream counters are outside a control library. |
| [milan-fpga FR-QOS-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L280) | excluded | None | Queue classification, shaping and bandwidth scheduling belong to the datapath. |
| [milan-fpga FR-QOS-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L281) | excluded | None | Queue classification, shaping and bandwidth scheduling belong to the datapath. |
| [milan-fpga FR-QOS-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L282) | excluded | None | Queue classification, shaping and bandwidth scheduling belong to the datapath. |
| [milan-fpga FR-MGT-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L287) | excluded | None | Identify outputs, AEM names and factory reset belong to product management. |
| [milan-fpga FR-MGT-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L288) | excluded | None | Identify outputs, AEM names and factory reset belong to product management. |
| [milan-fpga NFR-PERF-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L297) | excluded | None | Line rate and media packet rate need a real datapath and transport. |
| [milan-fpga NFR-PERF-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L298) | excluded | None | Line rate and media packet rate need a real datapath and transport. |
| [milan-fpga NFR-LAT-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L299) | excluded | None | Capture-to-render latency belongs to the media implementation. |
| [milan-fpga NFR-LAT-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L300) | port obligation | [MFLATENCY-01](#mflatency-01) | Added the applicable ACMP timing duty. AECP response timing is outside the cores. |
| [milan-fpga NFR-DET-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L301) | excluded | None | Media determinism is a datapath property. |
| [milan-fpga NFR-TIME-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L306) | excluded | None | Time synchronization, media-clock accuracy and PHC adjustment are outside these cores. |
| [milan-fpga NFR-TIME-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L307) | excluded | None | Time synchronization, media-clock accuracy and PHC adjustment are outside these cores. |
| [milan-fpga NFR-TIME-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L308) | excluded | None | Time synchronization, media-clock accuracy and PHC adjustment are outside these cores. |
| [milan-fpga NFR-SCUP-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L313) | excluded | None | Product shape generation, audio scale and device resource budgets are outside this library. Fixed core capacities remain explicit. |
| [milan-fpga NFR-SCUP-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L314) | excluded | None | Product shape generation, audio scale and device resource budgets are outside this library. Fixed core capacities remain explicit. |
| [milan-fpga NFR-SCUP-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L315) | excluded | None | Product shape generation, audio scale and device resource budgets are outside this library. Fixed core capacities remain explicit. |
| [milan-fpga NFR-SCUP-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L316) | excluded | None | Product shape generation, audio scale and device resource budgets are outside this library. Fixed core capacities remain explicit. |
| [milan-fpga NFR-SCOUT-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L321) | excluded | None | Hardware ownership, register ABI, future replicated endpoints and resource scaling are product duties. |
| [milan-fpga NFR-SCOUT-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L322) | port obligation | [MFOWNER-01](#mfowner-01) | Ported one-owner dispatch. Excluded build-selectable hardware placement, mailbox filters, AECP, SRP internals, time and media ownership. |
| [milan-fpga NFR-SCOUT-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L323) | port obligation | [MFSERVICE-01](#mfservice-01) | Ported the per-action 10 ms figure and applicable hooks as measurable port obligations. Excluded platform bus and audio/gPTP timing proofs. |
| [milan-fpga NFR-SCOUT-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L324) | excluded | None | Hardware ownership, register ABI, future replicated endpoints and resource scaling are product duties. |
| [milan-fpga NFR-SCOUT-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L325) | excluded | None | Hardware ownership, register ABI, future replicated endpoints and resource scaling are product duties. |
| [milan-fpga NFR-SCOUT-06](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L326) | excluded | None | Hardware ownership, register ABI, future replicated endpoints and resource scaling are product duties. |
| [milan-fpga NFR-SCOUT-07](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L327) | excluded | None | Hardware ownership, register ABI, future replicated endpoints and resource scaling are product duties. |
| [milan-fpga NFR-SCOUT-08](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L328) | excluded | None | Excluded the platform mailbox filter and bus-adapter campaign, as proposed. The portable input contract does not implement that hardware. |
| [milan-fpga NFR-RES-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L464) | excluded | None | Device utilization and headroom need a hardware implementation. |
| [milan-fpga NFR-REL-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L465) | ported | [MFRECOVERY-01](#mfrecovery-01); [MFRECOVERY-02](#mfrecovery-02) | Split tested core recovery from event detection, complete counters and media recovery at the port. |
| [milan-fpga NFR-REL-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L466) | excluded | None | Whole-system liveness monitors and restart policy belong to the application. |
| [milan-fpga NFR-OBS-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L467) | excluded | None | CSR, MAC, gPTP and AVDECC counter exposure are outside this library. Core diagnostics remain documented. |
| [milan-fpga NFR-MAINT-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L468) | excluded | None | The shared hardware/software entity generator is outside this library. Caller data must satisfy the entity port contract. |
| [milan-fpga NFR-PORT-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L469) | ported | [MFBUILD-01](#mfbuild-01) | Extended bare-metal portability to mandatory Linux and RV32 builds under the assignment. |
| [milan-fpga NFR-SEC-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/docs/reference/FR_NFR.md#L470) | port obligation | [MFENTITY-03](#mfentity-03) | Moved advertisement authentication policy to the caller-supplied entity configuration. Safe unauthenticated AECP behavior remains with the application; AECP is outside these cores. |
| [milan-fpga REQ-CSR-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L128) | excluded | None | Register maps, interrupts and clock-domain crossings are product hardware contracts. |
| [milan-fpga REQ-CSR-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L132) | excluded | None | Register maps, interrupts and clock-domain crossings are product hardware contracts. |
| [milan-fpga REQ-CSR-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L135) | excluded | None | Register maps, interrupts and clock-domain crossings are product hardware contracts. |
| [milan-fpga REQ-CSR-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L138) | excluded | None | Register maps, interrupts and clock-domain crossings are product hardware contracts. |
| [milan-fpga REQ-CSR-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L140) | excluded | None | Register maps, interrupts and clock-domain crossings are product hardware contracts. |
| [milan-fpga REQ-PTP-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L146) | excluded | None | PHC, gPTP, timestamps and AVTP uncertainty are outside these cores. |
| [milan-fpga REQ-PTP-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L148) | excluded | None | PHC, gPTP, timestamps and AVTP uncertainty are outside these cores. |
| [milan-fpga REQ-PTP-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L150) | excluded | None | PHC, gPTP, timestamps and AVTP uncertainty are outside these cores. |
| [milan-fpga REQ-PTP-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L152) | excluded | None | PHC, gPTP, timestamps and AVTP uncertainty are outside these cores. |
| [milan-fpga REQ-PTP-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L154) | excluded | None | PHC, gPTP, timestamps and AVTP uncertainty are outside these cores. |
| [milan-fpga REQ-PTP-06](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L156) | excluded | None | PHC, gPTP, timestamps and AVTP uncertainty are outside these cores. |
| [milan-fpga REQ-PTP-07](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L165) | excluded | None | PHC, gPTP, timestamps and AVTP uncertainty are outside these cores. |
| [milan-fpga REQ-PTP-08](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L167) | excluded | None | PHC, gPTP, timestamps and AVTP uncertainty are outside these cores. |
| [milan-fpga REQ-PTP-09](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L170) | excluded | None | PHC, gPTP, timestamps and AVTP uncertainty are outside these cores. |
| [milan-fpga REQ-CBS-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L241) | excluded | None | Credit-based shaper hardware and its verification are outside these cores. |
| [milan-fpga REQ-CBS-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L243) | excluded | None | Credit-based shaper hardware and its verification are outside these cores. |
| [milan-fpga REQ-CBS-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L245) | excluded | None | Credit-based shaper hardware and its verification are outside these cores. |
| [milan-fpga REQ-CBS-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L247) | excluded | None | Credit-based shaper hardware and its verification are outside these cores. |
| [milan-fpga REQ-CBS-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L249) | excluded | None | Credit-based shaper hardware and its verification are outside these cores. |
| [milan-fpga REQ-CBS-06](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L251) | excluded | None | Credit-based shaper hardware and its verification are outside these cores. |
| [milan-fpga REQ-CBS-07](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L253) | excluded | None | Credit-based shaper hardware and its verification are outside these cores. |
| [milan-fpga REQ-CBS-08](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L255) | excluded | None | Credit-based shaper hardware and its verification are outside these cores. |
| [milan-fpga REQ-CLS-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L265) | excluded | None | Packet classifiers and egress queues belong to the transport. Core framing preconditions remain port duties. |
| [milan-fpga REQ-CLS-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L267) | excluded | None | Packet classifiers and egress queues belong to the transport. Core framing preconditions remain port duties. |
| [milan-fpga REQ-CLS-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L268) | excluded | None | Packet classifiers and egress queues belong to the transport. Core framing preconditions remain port duties. |
| [milan-fpga REQ-CLS-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L270) | excluded | None | Packet classifiers and egress queues belong to the transport. Core framing preconditions remain port duties. |
| [milan-fpga REQ-CLS-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L272) | excluded | None | Packet classifiers and egress queues belong to the transport. Core framing preconditions remain port duties. |
| [milan-fpga REQ-CLS-06](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L274) | excluded | None | Packet classifiers and egress queues belong to the transport. Core framing preconditions remain port duties. |
| [milan-fpga REQ-CLS-07](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L276) | excluded | None | Packet classifiers and egress queues belong to the transport. Core framing preconditions remain port duties. |
| [milan-fpga REQ-CLS-08](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L278) | excluded | None | Packet classifiers and egress queues belong to the transport. Core framing preconditions remain port duties. |
| [milan-fpga REQ-CLS-09](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L280) | excluded | None | Packet classifiers and egress queues belong to the transport. Core framing preconditions remain port duties. |
| [milan-fpga REQ-CLS-10](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L282) | excluded | None | Packet classifiers and egress queues belong to the transport. Core framing preconditions remain port duties. |
| [milan-fpga REQ-MAC-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L288) | excluded | None | MAC, PHY, MDIO, interrupts and hardware statistics belong to the transport. |
| [milan-fpga REQ-MAC-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L290) | excluded | None | MAC, PHY, MDIO, interrupts and hardware statistics belong to the transport. |
| [milan-fpga REQ-MAC-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L292) | excluded | None | MAC, PHY, MDIO, interrupts and hardware statistics belong to the transport. |
| [milan-fpga REQ-MAC-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L294) | excluded | None | MAC, PHY, MDIO, interrupts and hardware statistics belong to the transport. |
| [milan-fpga REQ-MAC-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L297) | excluded | None | MAC, PHY, MDIO, interrupts and hardware statistics belong to the transport. |
| [milan-fpga REQ-MAC-06](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L298) | excluded | None | MAC, PHY, MDIO, interrupts and hardware statistics belong to the transport. |
| [milan-fpga REQ-MAC-07](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L300) | excluded | None | MAC, PHY, MDIO, interrupts and hardware statistics belong to the transport. |
| [milan-fpga REQ-MAC-08](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L302) | excluded | None | MAC, PHY, MDIO, interrupts and hardware statistics belong to the transport. |
| [milan-fpga REQ-VER-01](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L307) | excluded | None | Product RTL, image builders, board acceptance and release campaigns are outside portable-core verification. |
| [milan-fpga REQ-VER-02](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L309) | excluded | None | Product RTL, image builders, board acceptance and release campaigns are outside portable-core verification. |
| [milan-fpga REQ-VER-03](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L311) | excluded | None | Product RTL, image builders, board acceptance and release campaigns are outside portable-core verification. |
| [milan-fpga REQ-VER-04](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L314) | excluded | None | Excluded the product-wide bare-metal-only and generated-platform gates. This library instead requires its own full gates on Linux and RV32. |
| [milan-fpga REQ-VER-05](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L317) | excluded | None | Product RTL, image builders, board acceptance and release campaigns are outside portable-core verification. |
| [milan-fpga REQ-VER-06](https://github.com/kebag-logic/milan-fpga/blob/5603c353137e90c1fa95429f6d00ef7a2298d9ee/REQUIREMENTS.md#L322) | excluded | None | Product RTL, image builders, board acceptance and release campaigns are outside portable-core verification. |
| [milan-fpga #665 memory](https://github.com/kebag-logic/milan-fpga/issues/665#issuecomment-5992455815) | ported | [MFMEMORY-01](#mfmemory-01) | Ported no heap, static state, portable C11 and no OS in the cores. No platform allocator is imported. |
| [milan-fpga #665 testing](https://github.com/kebag-logic/milan-fpga/issues/665#issuecomment-6008744385) | ported | [MFQUALITY-01](#mfquality-01) | Ported host GoogleTest/GMock, coverage and mutation requirements. Platform suites and upstream lwSRP tests stay with their owners. |

<!-- requirements-port:end -->

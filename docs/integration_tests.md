# Integration Tests

The `tests/integration_tests/` directory contains a pytest-based end-to-end test suite that runs
the `heat_pump`, `hems`, and `ev_charger` demo binaries as subprocesses, drives them via their CLI stdin
interface, and verifies protocol behaviour by polling their log output.

CTest registers all eight modules: four EEBUS use cases, simultaneous-open
(SIMOPEN) stress, three-node HEMS + heat-pump + EV scenarios and stress, and
service shutdown timing. Direct pytest commands available as well.

**Supported platforms: Linux, macOS, and Windows.**

See [Testing](testing.md) for the test layout and general unit and integration
test workflows.

---

## Prerequisites

### Build the demo binaries

Follow the platform-specific build guide in [Building and Running](../README.md#building-and-running)
and ensure `heat_pump`, `hems`, and `ev_charger` binaries exist in `build/`.

### Python dependencies

Python 3.10 or newer with venv support is required. All integration runs, through
CTest or direct pytest, require the OpenSSL command-line tool on `PATH` to
generate temporary certificates.
Enable integration-test support:

```sh
cmake -S . -B build -DOPTION_OPENEEBUS_TESTS=ON -DOPTION_INTEGRATION_TESTS=ON
```

---

## TLS certificates

The demos use mutual TLS authentication. The `test_identities` session fixture
calls `tests/integration_tests/_certificates.py` to generate fresh HP, HEMS, and EV
certificates and private keys in a unique system temporary directory. Both CTest
and direct pytest use this fixture.

Each identity uses a self-signed P-256 EC certificate compatible with the
configured TLS 1.2 ECDHE-ECDSA cipher suites, SHA-256 signing, a
one-day validity period, and an unencrypted PEM private key. Trusted SKIs are
read from the generated certificates: HP and EV trust HEMS, while HEMS trusts
HP and, in three-node scenarios, EV.

One bundle is generated per pytest process and reused across its modules and
stress iterations. Each CTest module runs in a separate pytest process and
therefore receives distinct identities. Generation starts only when a test
requests the fixture; collection alone does not invoke OpenSSL.

The temporary directory is removed after node teardown, including test failures
and partial generation failures. Missing OpenSSL, generation errors, and commands
exceeding 30 seconds are reported as setup errors.

---

## Running the tests

Configure once to create the isolated Python environment and install its
requirements, then build the demo binaries before running CTest:

```sh
cmake --build build
ctest --test-dir build -L integration --output-on-failure
```

CTest gives each module distinct ports, mDNS names, and TLS identities, so the
suite can be run in parallel, for example with
`ctest --test-dir build -L integration -j 8 --output-on-failure`.

The EV stress module runs 20 iterations by default (`STRESS_TOTAL` overrides
this for pytest or CTest). Close timing runs 50 iterations. EV stress and close
timing have thirty-minute timeouts; other entries use ten minutes.

A standalone unit-test configuration (`cmake -S tests -B tests/build`) does
not register integration tests because it does not build the demo targets.

Run a single use-case module:

```sh
ctest --test-dir build -R '^integration_lpc$' --output-on-failure
```

Run the EV modules or the close-timing module:

```sh
ctest --test-dir build -L three_node --output-on-failure
ctest --test-dir build -R '^integration_close_timing$' --output-on-failure
```

To run integration tests without stress and timing measurements:

```sh
ctest --test-dir build -L integration -LE 'stress|debug_flags' --output-on-failure
```

Generate an HTML report:

```sh
build/tests/integration_tests/itest_venv/bin/python -m pytest tests/integration_tests/ --ignore=tests/integration_tests/test_close_timing.py --html=report.html --self-contained-html
```

Run with verbose output:

```sh
ctest --test-dir build -L integration -V
```

Run the three-node scenarios directly (build `ev_charger` along with the other demos):

```sh
build/tests/integration_tests/itest_venv/bin/python -m pytest tests/integration_tests/test_hems_hp_ev.py -v
```

The three-node stress module is `tests/integration_tests/test_hems_hp_ev_stress.py`.
Both three-node modules have the CTest label `three_node`; stress modules also
have `stress`, and close timing has `debug_flags`. All have `integration`.

The tests start the demos from the build directory that CMake wrote to
`tests/integration_tests/_build_config.py` when it configured the project (CTest adds that folder to `PYTHONPATH`).
When pytest is started by hand without it, they start the demos from `<repo>/build`; to use the build directory of
another configuration, put its `tests/integration_tests` folder on `PYTHONPATH`.

On Windows, replace `build/tests/integration_tests/itest_venv/bin/python` in the direct
pytest commands with `build/tests/integration_tests/itest_venv/Scripts/python.exe`.

---

## Test modules

Each module shares a single SHIP connection across all its tests (pytest `module` scope),
so setup cost is paid once per file rather than once per test.

| Module | Use case | Tests |
|---|---|---|
| `test_lpc.py` | Limitation of Power Consumption | 9 + 1 xfail |
| `test_lpp.py` | Limitation of Power Production | 9 + 1 xfail |
| `test_mpc.py` | Monitoring of Power Consumption | 5 |
| `test_mgcp.py` | Monitoring of Grid Connection Point | 7 |
| `test_simopen_stress.py` | SIMOPEN tiebreaker stress test | 1 |
| `test_close_timing.py` | Service shutdown timing | 1 (debug flags required) |
| `test_hems_hp_ev.py` | Three-node MPC/LPC and EV disconnect | 4 |
| `test_hems_hp_ev_stress.py` | Three-node MPC/LPC and shutdown stress | 1 |
| `test_foreign_binding_delete.py` | A device cannot delete the binding of another device (heat pump + two HEMS) | 2 |

### Foreign binding delete test

`test_foreign_binding_delete.py` starts one heat pump and two HEMS. The first HEMS controls the heat pump. The second
HEMS sends binding deletes that name the bindings of the first one as the ones to delete, and the test checks that the
first HEMS can still write to the heat pump.

The second HEMS runs with another `--serial`, so that it has its own SPINE device address. It sends the
deletes with the `raw` CLI command, which sends a datagram to a connected node exactly as it is typed (see below).
The test takes the feature addresses from the bind requests the first HEMS logged, which is why the library is built
with `SENDER_DEBUG` for the integration tests.

### The `raw` CLI command

```
raw <remote_ski> <datagram>
```

The datagram is the rest of the line, spaces included, and nothing is built, parsed or checked: it can be broken on
purpose, for the tests of how a node handles unexpected messages. `_spine_datagrams.py` has helpers to build
datagrams and to read the ones a node logged. The message counter is not filled in: the helpers hand out counters
from a range far above the ones the nodes use.

The command exists only if the library is built with `OPTION_INTEGRATION_TESTS=ON`, and only the `hems` demo
registers it (`EEBUS_CLI_SET_RAW`). It runs under the lock of the local device, like the other sends.

A command line has to fit the command line buffer of the demos. `OPTION_CLI_BUFFER_SIZE` sets it (default 200, and
2048 if `OPTION_INTEGRATION_TESTS=ON` is set when the build directory is first configured). A longer line is cut by
`fgets()` and its rest is read as another command, so the helper fails if a command does not fit.

### Close-timing test

`test_close_timing.py` measures wall-clock time from `EebusService::Stop()` to
`EebusService::Destruct()` over multiple iterations. It manages its own per-iteration
process pairs independently of the shared-connection fixture used by other modules.

The number of iterations can be overridden:

```sh
build/tests/integration_tests/itest_venv/bin/python -m pytest tests/integration_tests/test_close_timing.py --close-timing-iter=20
```

**Required compile-time flags:** `EEBUS_SERVICE_DEBUG=1` and `SHIP_NODE_DEBUG=1`
(see [Enabling debug flags](#enabling-debug-flags))

---

## Enabling debug flags

The debug flags default to `0` in the source. Configuring integration tests
through the repository root automatically sets `EEBUS_SERVICE_DEBUG=1` and
`SHIP_NODE_DEBUG=1` on the `openeebus` library, where these logs are produced.
This enables shutdown timestamps and SIMOPEN diagnostics for every demo.

For a build without CTest integration support, enable them explicitly before
running the debug modules through pytest:

```sh
cmake -S . -B build -DOPTION_INTEGRATION_TESTS=OFF -DCMAKE_C_FLAGS="-DEEBUS_SERVICE_DEBUG=1 -DSHIP_NODE_DEBUG=1"
```

The flags are defined in:

- `EEBUS_SERVICE_DEBUG` — `src/service/service/eebus_service.c`
- `SHIP_NODE_DEBUG` — `src/ship/ship_node/ship_node.c`

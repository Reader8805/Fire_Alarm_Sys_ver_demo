$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
New-Item -ItemType Directory -Force build/tests | Out-Null
& gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -ICore/Inc tests/test_core.c Core/Src/fd_model.c Core/Src/fd_protocol.c Core/Src/fd_clock.c -o build/tests/test_core.exe
if ($LASTEXITCODE) { throw 'Host compile failed' }
& ./build/tests/test_core.exe
if ($LASTEXITCODE) { throw 'Host tests failed' }
& gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -Itests/stubs -ICore/Inc tests/test_storage.c Core/Src/fd_storage.c -o build/tests/test_storage.exe
if ($LASTEXITCODE) { throw 'Storage host compile failed' }
& ./build/tests/test_storage.exe
if ($LASTEXITCODE) { throw 'Storage tests failed' }
& gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -include tests/mqtt_test_config.h -Itests/stubs -ICore/Inc tests/test_cellular.c Core/Src/fd_cellular.c Core/Src/fd_model.c Core/Src/fd_clock.c -o build/tests/test_cellular.exe
if ($LASTEXITCODE) { throw 'Cellular host compile failed' }
& ./build/tests/test_cellular.exe
if ($LASTEXITCODE) { throw 'Cellular tests failed' }
& gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -Itests/stubs -ICore/Inc tests/test_app.c Core/Src/fd_app.c Core/Src/fd_zigbee.c Core/Src/fd_model.c Core/Src/fd_protocol.c Core/Src/fd_clock.c Core/Src/fd_ui.c -o build/tests/test_app.exe
if ($LASTEXITCODE) { throw 'Application host compile failed' }
& ./build/tests/test_app.exe
if ($LASTEXITCODE) { throw 'Application integration tests failed' }
& gcc -std=c11 -Wall -Wextra -Werror -Wpedantic -Itests/stubs -ICore/Inc tests/test_zigbee.c Core/Src/fd_zigbee.c Core/Src/fd_protocol.c -o build/tests/test_zigbee.exe
if ($LASTEXITCODE) { throw 'ZigBee host compile failed' }
& ./build/tests/test_zigbee.exe
if ($LASTEXITCODE) { throw 'ZigBee tests failed' }

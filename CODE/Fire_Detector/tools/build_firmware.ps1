param([string]$Gcc = '', [string]$Output = 'build/firmware')
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
if ((Get-Content STM32F103VETX_FLASH.ld -Raw) -notmatch 'LENGTH\s*=\s*508K') {
    throw 'Reserve the last 4KB for fd_storage: FLASH LENGTH must be 508K in the linker script.'
}
if (!$Gcc) {
    $tool = Get-Command arm-none-eabi-gcc -ErrorAction SilentlyContinue
    if ($tool) { $Gcc = $tool.Source }
    else {
        $tool = Get-ChildItem 'C:/ST' -Recurse -Filter arm-none-eabi-gcc.exe -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -like '*13.3.rel1*' } | Select-Object -First 1
        if (!$tool) { throw 'ARM GCC not found. Pass -Gcc with STM32CubeIDE toolchain path.' }
        $Gcc = $tool.FullName
    }
}
New-Item -ItemType Directory -Force $Output | Out-Null
$flags = @('-mcpu=cortex-m3','-mthumb','-mfloat-abi=soft','-std=gnu11','-g3','-Og',
    '-DUSE_HAL_DRIVER','-DSTM32F103xE','-DDEBUG','-ffunction-sections','-fdata-sections',
    '-Wall','-Wextra','-Werror','-fstack-usage','--specs=nano.specs',
    '-ICore/Inc','-IDrivers/STM32F1xx_HAL_Driver/Inc','-IDrivers/STM32F1xx_HAL_Driver/Inc/Legacy',
    '-IDrivers/CMSIS/Device/ST/STM32F1xx/Include','-IDrivers/CMSIS/Include')
$sources = @(Get-ChildItem Core/Src/*.c) + @(Get-ChildItem Drivers/STM32F1xx_HAL_Driver/Src/*.c |
    Where-Object { $_.Name -notlike '*_template.c' })
$objects = @()
foreach ($source in $sources) {
    $obj = Join-Path $Output ($source.BaseName + '.o')
    & $Gcc @flags -c $source.FullName -o $obj
    if ($LASTEXITCODE) { throw "Compile failed: $($source.Name)" }
    $objects += $obj
}
$startup = Get-ChildItem Core/Startup/*.s | Select-Object -First 1
$obj = Join-Path $Output 'startup.o'
& $Gcc -mcpu=cortex-m3 -mthumb -c $startup.FullName -o $obj
if ($LASTEXITCODE) { throw 'Startup assembly failed' }
$objects += $obj
$elf = Join-Path $Output 'Fire_Detector.elf'
$map = Join-Path $Output 'Fire_Detector.map'
& $Gcc @objects -mcpu=cortex-m3 -mthumb -mfloat-abi=soft --specs=nosys.specs --specs=nano.specs `
    '-TSTM32F103VETX_FLASH.ld' '-Wl,--gc-sections' "-Wl,-Map=$map" '-Wl,--print-memory-usage' -o $elf
if ($LASTEXITCODE) { throw 'Link failed' }
$binDir = Split-Path $Gcc
& (Join-Path $binDir 'arm-none-eabi-size.exe') $elf
& (Join-Path $binDir 'arm-none-eabi-objcopy.exe') -O ihex $elf (Join-Path $Output 'Fire_Detector.hex')
if ($LASTEXITCODE) { throw 'HEX generation failed' }
Write-Host "Built $elf (compile/link only; no programming performed)."

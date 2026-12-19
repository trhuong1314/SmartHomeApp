param(
    [Parameter(Mandatory=$true)]
    [ValidateSet('check','prepare','clean','test','flash-hint')]
    [string]$Action,
    [ValidateSet('baremetal','rtos')][string]$App = 'baremetal',
    [string]$CmsisDir = 'cmsis',
    [string]$FreeRtosDir = 'third_party/freertos',
    [string]$Heap = '4'
)
$ErrorActionPreference = 'Stop'
$firmwareRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
Set-Location -LiteralPath $firmwareRoot
$buildPath = [IO.Path]::GetFullPath((Join-Path $firmwareRoot "build/$App"))
switch ($Action) {
    'check' {
        $required = @('startup/startup_stm32f103.c', 'linker/stm32f103c8.ld', "app_$App/main.c",
            "$CmsisDir/stm32f103xb.h", "$CmsisDir/core_cm3.h", "$CmsisDir/system_stm32f1xx.h",
            "$CmsisDir/cmsis_version.h", "$CmsisDir/cmsis_compiler.h", "$CmsisDir/cmsis_gcc.h")
        if ($App -eq 'rtos') {
            $required += 'app_rtos/FreeRTOSConfig.h'
            foreach ($file in @('tasks.c','queue.c','list.c','timers.c','event_groups.c','stream_buffer.c',
                'include/FreeRTOS.h','portable/GCC/ARM_CM3/port.c','portable/GCC/ARM_CM3/portmacro.h')) {
                $required += "$FreeRtosDir/$file"
            }
            if ($Heap -ne 'none') {
                if ($Heap -notmatch '^[1-5]$') { throw 'FREERTOS_HEAP must be 1..5 or none.' }
                $required += "$FreeRtosDir/portable/MemMang/heap_$Heap.c"
            }
        }
        $missing = @($required | Where-Object { -not (Test-Path -LiteralPath $_ -PathType Leaf) })
        if ($missing.Count -gt 0) {
            Write-Host 'Build not ready. Add these files yourself:'
            $missing | ForEach-Object { Write-Host "  $_" }
            Write-Host 'See README.md for required inputs; application main is written by the student.'
            exit 1
        }
    }
    'prepare' { New-Item -ItemType Directory -Force -Path $buildPath | Out-Null }
    'clean' {
        # Chỉ xóa đúng thư mục build của app, không đi qua junction/symlink.
        $expected = Join-Path (Join-Path $firmwareRoot 'build') $App
        if ($buildPath -ne [IO.Path]::GetFullPath($expected)) { throw 'Invalid clean target.' }
        foreach ($part in @((Join-Path $firmwareRoot 'build'),$buildPath)) {
            if ((Test-Path -LiteralPath $part) -and
                ((Get-Item -LiteralPath $part -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw "Refusing to clean through a link: $part"
            }
        }
        if (Test-Path -LiteralPath $buildPath) {
            $links = @(Get-ChildItem -LiteralPath $buildPath -Force -Recurse |
                Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint })
            if ($links.Count -gt 0) { throw 'Refusing to clean a build directory containing links.' }
            Remove-Item -LiteralPath $buildPath -Recurse -Force
        }
        Write-Host "Cleaned build/$App (host tests preserved)."
    }
    'test' {
        $tests = @(Get-ChildItem -LiteralPath 'tests/host' -Filter 'test_*.c' -File)
        if ($tests.Count -eq 0) {
            Write-Host 'SKIP: no tests/host/test_*.c yet; no tests have passed or run.'
        }
        foreach ($test in $tests) {
            $exe = Join-Path $firmwareRoot ('build/host/' + $test.BaseName + '.exe')
            if (-not (Test-Path -LiteralPath $exe)) { throw "Test binary missing: $exe" }
            & $exe
            if ($LASTEXITCODE -ne 0) { throw "Test failed: $($test.Name), exit=$LASTEXITCODE" }
            Write-Host "PASS: $($test.Name)"
        }
    }
    'flash-hint' {
        Write-Host 'Run these commands yourself after a successful build; nothing is flashed here.'
        Write-Host 'STM32_Programmer_CLI.exe -c port=SWD'
        Write-Host ('STM32_Programmer_CLI.exe -c port=SWD -w "build/' + $App + '/firmware.elf" -v -rst')
        Write-Host 'ELF carries load addresses. BIN requires the Flash base address 0x08000000.'
    }
}

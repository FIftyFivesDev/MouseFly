param(
    [Parameter(Mandatory)] [string] $ViseSdk,
    [Parameter(Mandatory)] [string] $MinHook
)

$ErrorActionPreference = 'Stop'
$sdk = (Resolve-Path -LiteralPath $ViseSdk).Path
$minHookDir = (Resolve-Path -LiteralPath $MinHook).Path
$buildDir = New-Item -ItemType Directory -Force -Path (Join-Path $PSScriptRoot '..\build')

function Invoke-Compiler([string[]] $Arguments) {
    & cl.exe /nologo @Arguments
    if ($LASTEXITCODE -ne 0) { throw "cl.exe exited with code $LASTEXITCODE" }
}

Push-Location -LiteralPath $buildDir.FullName
try {
    Invoke-Compiler @(
        '/std:c11', '/O2', '/MT', '/c', "/I$minHookDir\include", "/I$minHookDir\src",
        "$minHookDir\src\buffer.c", "$minHookDir\src\hook.c",
        "$minHookDir\src\trampoline.c", "$minHookDir\src\hde\hde64.c"
    )
    $objects = @('buffer.obj', 'hook.obj', 'trampoline.obj', 'hde64.obj')
    $cppFlags = @('/std:c++20', '/EHsc', '/O2', '/MT', "/I$sdk", "/I$minHookDir\include")
    Invoke-Compiler ($cppFlags + @('/LD', '/Fe:MouseFlyTrueKeys.asi', "$PSScriptRoot\truekeys_compat.cpp") + $objects)
    Invoke-Compiler ($cppFlags + @('/Fe:test_truekeys_compat.exe', "$PSScriptRoot\test_truekeys_compat.cpp") + $objects + @('/link', 'user32.lib'))
    & .\test_truekeys_compat.exe
    if ($LASTEXITCODE -ne 0) { throw 'MouseFly TrueKeys add-on test failed.' }

    $cFlags = @('/std:c11', '/O2', '/MT', '/D_CRT_SECURE_NO_WARNINGS')
    Invoke-Compiler ($cFlags + @('/LD', '/Fe:MouseFly.dll', "$PSScriptRoot\mousefly.c", '/link', 'user32.lib'))
    Invoke-Compiler ($cFlags + @('/Fe:test_truekeys.exe', "$PSScriptRoot\test_truekeys.c", '/link', 'user32.lib'))
    & .\test_truekeys.exe
    if ($LASTEXITCODE -ne 0) { throw 'MouseFly stick test failed.' }
} finally {
    Pop-Location
}

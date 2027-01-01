param([Parameter(Mandatory=$true)] [string]$BuildDir, [string]$Cargo='cargo')
$ErrorActionPreference='Stop'
$env:CARGO_TARGET_DIR=Join-Path $BuildDir 'cargo'
# Cargo's encoded form supports a path with spaces, and deliberately avoid any machine
# paths in the released DLL. Set this here, not inside an MSBuild project XML.
$paths=@("$PSScriptRoot=.","$env:USERPROFILE=user","$BuildDir=build")
$parts=@(); foreach($p in $paths){$parts += "--remap-path-prefix=$p";$parts += ("--remap-path-prefix="+$p.Replace('\','/'))}
$env:CARGO_ENCODED_RUSTFLAGS=$parts -join [char]31
& $Cargo build --release --locked --offline --manifest-path (Join-Path $PSScriptRoot 'core\Cargo.toml')
exit $LASTEXITCODE

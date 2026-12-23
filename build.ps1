param([switch]$Fet,[switch]$Hsdc,[switch]$GateCheck,[switch]$MosTransfer,[switch]$MosDiag,[switch]$MosIso,[switch]$MosPath,[switch]$MosSource)
if (([int]$Fet.IsPresent + [int]$Hsdc.IsPresent + [int]$GateCheck.IsPresent + [int]$MosTransfer.IsPresent + [int]$MosDiag.IsPresent + [int]$MosIso.IsPresent + [int]$MosPath.IsPresent + [int]$MosSource.IsPresent) -gt 1) { throw 'Choose one build target' }
$src = if ($MosSource -or $Hsdc -or $GateCheck -or $MosTransfer -or $MosDiag -or $MosIso -or $MosPath) { 'hsdc.c' } else { 'AD5940Main.c' }
$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
$bin='C:/Keil_v5/ARM/ARMCLANG/bin'
$df="$env:LOCALAPPDATA/Arm/Packs/AnalogDevices/ADuCM302x_DFP/3.2.0"
$core="$env:LOCALAPPDATA/Arm/Packs/ARM/CMSIS/6.4.0/CMSIS/Core/Include"
$out = if ($MosSource) { 'build/mos_source' } elseif ($MosPath) { 'build/mos_path' } elseif ($MosIso) { 'build/mos_iso' } elseif ($MosDiag) { 'build/mos_diag' } elseif ($MosTransfer) { 'build/mos_transfer' } elseif ($GateCheck) { 'build/gatecheck' } elseif ($Hsdc) { 'build/hsdc' } elseif ($Fet) { 'build/fet100' } else { 'build' }
New-Item -ItemType Directory -Force $out | Out-Null
$hex = if ($MosSource) { "$out/mos_source_v9.hex" } elseif ($MosPath) { "$out/mos_path_v7.hex" } elseif ($MosIso) { "$out/mos_iso_v3.hex" } elseif ($MosDiag) { "$out/mos_diag.hex" } elseif ($MosTransfer) { "$out/mos_transfer_v8.hex" } elseif ($GateCheck) { "$out/gatecheck.hex" } elseif ($Hsdc) { "$out/hsdc.hex" } elseif ($Fet) { "$out/fet100.hex" } else { "$out/app.hex" }
if(Test-Path -LiteralPath $hex){Remove-Item -LiteralPath $hex}
$flags=@('--target=arm-arm-none-eabi','-mcpu=cortex-m3','-mthumb','-Oz','-g','-std=gnu11','-ffunction-sections','-fdata-sections','-D__MICROLIB','-DCHIPSEL_594X','-DADI_DEBUG','-D__ADUCM3029__','-Ilib',"-I$df/Include","-I$df/Include/config","-I$core")
if ($Fet) { $flags += '-DFET100' }
if ($GateCheck) { $flags += '-DGATE_CHECK' }
if ($MosDiag) { $flags += '-DMOS_DIAG' }
if ($MosSource) { $flags += @('-DMOS_TRANSFER','-DMOS_V8','-DMOS_SOURCE') }
if ($MosTransfer -or $MosDiag) { $flags += '-DMOS_TRANSFER' }
if ($MosTransfer) { $flags += '-DMOS_V8' }
if ($MosPath) { $flags += @('-DMOS_ISO','-DMOS_PATH') }
if ($MosIso) { $flags += '-DMOS_ISO' }
$objs=@()
foreach($f in @('main.c',$src,'ADICUP3029Port.c','Amperometric.c','lib/ad5940.c','system_ADuCM3029.c')){
 $o="$out/"+[IO.Path]::GetFileNameWithoutExtension($f)+'.o'
 & "$bin/armclang.exe" @flags -c $f -o $o
 if($LASTEXITCODE){throw "Compilation failed: $f"}
 $objs+=$o
}
& "$bin/armclang.exe" --target=arm-arm-none-eabi -mcpu=cortex-m3 -x assembler-with-cpp -U__STDC__ -Wno-builtin-macro-redefined -E -P "-I$df/Include" "-I$df/Include/config" "$df/Source/ARM/startup_ADuCM3029.s" -o $out/startup.s
if($LASTEXITCODE){throw 'Preprocessing failed'}
& "$bin/armasm.exe" --cpu Cortex-M3 --pd '__MICROLIB SETA 1' $out/startup.s -o $out/startup.o
if($LASTEXITCODE){throw 'Assembly failed'}
& "$bin/armlink.exe" --cpu=Cortex-M3 --library_type=microlib --entry=Reset_Handler '--keep=system_ADuCM3029.o(.security_options)' --scatter=memory.sct --map --symbols --list=$out/app.map --info=totals $out/startup.o @objs -o $out/app.axf
if($LASTEXITCODE){throw 'Link failed'}
& "$bin/fromelf.exe" --i32combined --output=$out/app.pending $out/app.axf
if($LASTEXITCODE){throw 'HEX failed'}
& python verify.py $out/app.pending
if($LASTEXITCODE){throw 'Image validation failed'}
Move-Item -LiteralPath $out/app.pending -Destination $hex
Write-Host "Verified firmware: $hex"
Select-String 'Total .*Size' $out/app.map


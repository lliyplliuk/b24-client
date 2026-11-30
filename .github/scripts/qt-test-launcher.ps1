# CTest launcher shared by the Windows and Linux CI jobs: mirrors Qt test output into BX_QTTEST_LOG_DIR.
$test = $args[0]
$testArgs = @($args | Select-Object -Skip 1)
$log = Join-Path $env:BX_QTTEST_LOG_DIR "$([IO.Path]::GetFileNameWithoutExtension($test)).txt"
& $test @testArgs -o '-,txt' -o "$log,txt"
exit $LASTEXITCODE

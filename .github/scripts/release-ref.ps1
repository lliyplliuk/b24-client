# Packages are built only for a push to main or to a stable version tag (the refs the publish job accepts).
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_EVENT_NAME -ceq 'push' -and
    ($env:GITHUB_REF -ceq 'refs/heads/main' -or
     ($env:GITHUB_REF_TYPE -ceq 'tag' -and
      $env:GITHUB_REF_NAME -cmatch '^v?(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\z'))) {
  'release=true' | Out-File -FilePath $env:GITHUB_OUTPUT -Encoding utf8 -Append
} else {
  Write-Output 'Skipping packaging for a non-release ref.'
}

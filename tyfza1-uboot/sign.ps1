using namespace System.Security.Cryptography
# Requires PowerShell 7 on the Windows account that owns the update key.
param([switch]$Initialize, [string]$Package, [string]$OutputFile, [string]$ExpectedSHA256)
$ErrorActionPreference='Stop'
$name='TYFZA1-BL33-update-v1'
$pub=Join-Path $PSScriptRoot 'update-public.hex'
if ($Initialize -and ![CngKey]::Exists($name)) {
    if(Test-Path -LiteralPath $pub){throw 'Signing key unavailable. Public key already pinned.'}
    $policy=[CngKeyCreationParameters]::new()
    $policy.KeyUsage=[CngKeyUsages]::Signing
    $policy.ExportPolicy=[CngExportPolicies]::None
    $policy.Parameters.Add([CngProperty]::new('Length',[BitConverter]::GetBytes([int]2048),[CngPropertyOptions]::None))
    $key=[CngKey]::Create([CngAlgorithm]::Rsa,$name,$policy)
} else {
    $key=[CngKey]::Open($name)
}
$rsa=[RSACng]::new($key)
try {
    if ($rsa.KeySize -ne 2048) {throw 'Expected RSA-2048'}
    $hex=[Convert]::ToHexString($rsa.ExportRSAPublicKey())
    if($Initialize -and !(Test-Path -LiteralPath $pub)){
        [IO.File]::WriteAllText($pub,$hex+[char]10)
    }
    if([IO.File]::ReadAllText($pub).Trim() -cne $hex){throw 'Different signing key'}
    if($Initialize){Write-Output 'Public key pinned. Private key stays in the current user CNG store.';return}
    if(!$OutputFile -or !$Package -or !$ExpectedSHA256){throw 'Missing package, expected digest or output filename'}
    $data=[IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Package).Path)
    if([Convert]::ToHexString([SHA256]::HashData($data)) -ne $ExpectedSHA256){throw 'Digest mismatch'}
    if([Text.Encoding]::ASCII.GetString($data,0,8) -cne 'TYFBL331' -or $data.Length -gt 524032 -or $data.Length -lt 1048){throw 'Not a TYFZA1 update'}
    $sig=$rsa.SignData($data,[HashAlgorithmName]::SHA256,[RSASignaturePadding]::Pkcs1)
    if(!$rsa.VerifyData($data,$sig,[HashAlgorithmName]::SHA256,[RSASignaturePadding]::Pkcs1)){throw 'Signature check failed'}
    $file=[IO.File]::Open($OutputFile,[IO.FileMode]::CreateNew)
    try { $file.Write($data,0,$data.Length);$file.Write($sig,0,$sig.Length) } finally { $file.Dispose() }
    Get-FileHash -LiteralPath $OutputFile -Algorithm SHA256
} finally {
    $rsa.Dispose()
    $key.Dispose()
}

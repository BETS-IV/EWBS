# Verify new rendering candidate names/layouts against the user's *installed* game.
# This checks names and layout only; it cannot establish CreateRuntimeEntity semantics.
param([string]$GameDir = 'F:\Steam\steamapps\common\DoorKickers2')
$ErrorActionPreference = 'Stop'
$sym = Join-Path $PSScriptRoot 'symtest.exe'
if (-not (Test-Path $sym)) { throw 'Missing symtest.exe' }
if (-not (Test-Path (Join-Path $GameDir 'DoorKickers2.pdb'))) { Write-Warning 'PDB absent; symtest may use a matching symbol pack.' }

function Check([string]$Kind,[string]$Name,[string[]]$Needles) {
    Write-Host "=== $Kind $Name ==="
    $out = & $sym $GameDir $Kind $Name 2>&1 | Out-String
    $code = $LASTEXITCODE
    Write-Host $out
    if ($code -ne 0) {throw "symtest lookup failed: $Name"}
    foreach($needle in $Needles) {
        if (-not $out.Contains($needle)) {throw "Missing expected name '$needle' in $Name"}
    }
}
Check '--find' 'GameClient::CreateRuntimeEntity' @('GameClient::CreateRuntimeEntity')
Check '--find' 'Entity_Common::SetTransform' @('?SetTransform@Entity_Common@@QEAAXAEBVVector3@@AEBVMatrix3@@M@Z')
Check '--find' 'Entity_Client::Init' @('Entity_Client::Init')
Check '--find' 'Decal_Client::Init' @('Decal_Client::Init')
Check '--enum' 'Entity_Common::eEntityFlags' @('EF_DELETE_ME')
Check '--type' 'Entity_Common' @('m_timeToAutoDelete')
Check '--find' 'CollisionWorld::RaycastClosestHit' @('RaycastClosestHit')
Check '--find' 'Decal_Client::s_anyDecalsChanged' @('s_anyDecalsChanged')
Check '--type' 'GameClient' @('m_entities')
Check '--type' 'GameCommon' @('m_pCollisionWorld')
Check '--type' 'Entity_Common' @('m_id','m_pTemplate','m_collisionEntityIndex')
Check '--type' 'LinkedList<Entity_Client>' @('head','next','owner')
Check '--type' 'CollisionWorld::sRaycastParams' @('origin','unitDir','distance','flags','ignoreEntity','pFilterCallback')
Check '--type' 'CollisionWorld::sRaycastResult' @('position','normal','pEntity')
Check '--type' 'Matrix3' @('36 bytes')
Check '--enum' 'eCollisionFlags' @('COL_SOLID','COL_MOVEMENT_BLOCK')
# Supplemental bindings are optional in the DLL; report missing ones but keep the previous client-side probe available.
function OptionalCheck([string]$Kind,[string]$Name,[string[]]$Needles) {
    try { Check $Kind $Name $Needles }
    catch { Write-Warning "Supplemental lookup unavailable: $Name ($_)"; }
}
OptionalCheck '--type' 'tinyxml2::XMLDocument' @('888 bytes')
OptionalCheck '--enum' 'tinyxml2::Whitespace' @('PRESERVE_WHITESPACE')
OptionalCheck '--find' 'tinyxml2::XMLDocument::XMLDocument' @('XMLDocument')
OptionalCheck '--find' 'tinyxml2::XMLDocument::~XMLDocument' @('XMLDocument')
OptionalCheck '--find' 'tinyxml2::XMLDocument::NewElement' @('NewElement')
OptionalCheck '--find' 'tinyxml2::XMLNode::InsertEndChild' @('InsertEndChild')
OptionalCheck '--find' 'tinyxml2::XMLElement::SetAttribute' @('SetAttribute')
OptionalCheck '--type' 'Entity_Client' @('m_renderObjects','m_bHiddenInFOW','m_pRenderObject2D')
OptionalCheck '--type' 'Entity_Common' @('m_origin','m_scale','m_flags','m_minWorld','m_maxWorld','m_timeToAutoDelete')
OptionalCheck '--type' 'List<unsigned int>' @('m_elements')
OptionalCheck '--find' 'Human_Server::GetDefaultMoveSpeed' @('Human_Server::GetDefaultMoveSpeed')
OptionalCheck '--find' 'GameClient::Net_IsCoopGame' @('GameClient::Net_IsCoopGame')
OptionalCheck '--find' 'GameServer::Update' @('GameServer::Update')
OptionalCheck '--find' 'Human_Server::typeList' @('Human_Server::typeList')
OptionalCheck '--type' 'LinkedList<Human_Server>' @('head','next','owner')
Write-Host 'Native candidate name checks passed. Read printed layouts; inspect XML/telemetry resolution in dry run. The in-game probe is still mandatory.' 

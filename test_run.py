import subprocess

inputs = [
    '6',   # Alpine
    '3',   # Race
    '1',   # Interactive
    '4',   # Hard tire
    '3',   # Pit Car 1
    '3',   # Soft
    '2',   # Push mode
    '1',
    '3',   # Pit Car 1 lan 2
    '2',   # Medium
    '6',   # Auto finish
    '5', '5', '5', '5', '5', '5', '5', '5', '5', '5',
    '0',
]

result = subprocess.run(
    [r'.\Project7\x64\Debug\Project7.exe'],
    input='\n'.join(inputs) + '\n',
    text=True, capture_output=True, timeout=60
)
print('EXIT CODE:', result.returncode)
if result.stderr:
    print('STDERR:', result.stderr[:300])

out = result.stdout
lines = out.splitlines()

# OVR > 99
ovr_issues = [l for l in lines if 'OVR:' in l and any('OVR: ' + str(x) in l for x in range(100, 120))]
print('OVR > 99:', ovr_issues if ovr_issues else 'None - OK')

# Tire wear overflow (negative or >100%)
tire_issues = []
for l in lines:
    if 'Tire:' in l and '(' in l:
        part = l.split('(')[-1].split('%')[0].strip()
        try:
            val = int(part)
            if val < 0 or val > 100:
                tire_issues.append(l)
        except:
            pass
print('Tire wear OOB:', tire_issues[:3] if tire_issues else 'None - OK')

# Negative budget
neg_budget = [l for l in lines if ('Room: $-' in l or 'Reserve: $-' in l)]
print('Negative budget:', neg_budget[:3] if neg_budget else 'None - OK')

# Season lines
season_lines = [l for l in lines if 'Season' in l and '| Round' in l]
seasons_seen = sorted(set(l.split('|')[0].strip() for l in season_lines))
print(f'Seasons seen: {len(seasons_seen)}')
if season_lines:
    print('Last season:', season_lines[-1])

# Pipeline events
aging_lines = [l for l in lines if '[Pipeline]' in l]
print(f'\nPipeline events ({len(aging_lines)}):')
for l in aging_lines[:10]:
    print(' ', l)

# DNF distribution
dnf_mech = sum(1 for l in lines if 'DNF (Mechanical)' in l)
dnf_crash = sum(1 for l in lines if 'DNF (Crash)' in l)
print(f'\nDNFs - Mechanical: {dnf_mech}, Crash: {dnf_crash}')


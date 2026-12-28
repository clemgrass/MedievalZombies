#!/usr/bin/env bash
# Configura labels y milestones del repo. Se puede correr varias veces.
set -euo pipefail

REPO="clemgrass/MedievalZombies"

# Labels por defecto de GitHub que no usamos.
for label in accessibility bug documentation duplicate enhancement \
  "good first issue" "help wanted" invalid question wontfix; do
  gh label delete "$label" --repo "$REPO" --yes 2>/dev/null || true
done

create() { gh label create "$1" --repo "$REPO" --color "$2" --description "$3" --force; }

for t in épica tarea bug investigación; do
  create "tipo:$t" 5319e7 "Tipo de ticket"
done
for a in core graphics slicing physics animation ai gameplay audio ui tooling docs contenido; do
  create "área:$a" 0e8a16 "Área del proyecto"
done
create "modo:dirigido" fbca04 "El autor explica el flujo y elige entre opciones antes del código (ADR-0014, ADR-0037)"
create "modo:propuesto" fbca04 "Claude propone el diseño y el autor elige antes del código (ADR-0014, ADR-0037)"
create "deuda-técnica" d93f0b "Atajo deliberado que hay que pagar (ADR-0014)"

# Labels que ya no se usan.
for label in "owner:autor" "owner:claude" "tipo:feature"; do
  gh label delete "$label" --repo "$REPO" --yes 2>/dev/null || true
done

existing=$(gh api "repos/$REPO/milestones?state=all" -q '.[].title')
for m in "M0 – Base" "M1 – Decisiones fundacionales"; do
  if ! grep -qxF "$m" <<<"$existing"; then
    gh api "repos/$REPO/milestones" -f title="$m" >/dev/null
  fi
done

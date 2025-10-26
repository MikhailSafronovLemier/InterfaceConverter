#!/bin/bash
set -euo pipefail

SRC="${1:-}"
if [ -z "$SRC" ]; then
  echo "Usage: $0 /abs/path/to/RS_Gateway/backend"
  exit 1
fi

REPO="https://github.com/MikhailSafronovLemier/InterfaceConverter.git"
WORK="${WORK:-$HOME/tmp/InterfaceConverter_sync}"
BRANCH="update-backend-$(date +%Y%m%d)"

[ -d "$WORK" ] || mkdir -p "$WORK"
cd "$WORK"

if [ ! -d InterfaceConverter/.git ]; then
  git clone "$REPO" InterfaceConverter
fi

cd InterfaceConverter
git fetch origin
git checkout -b "$BRANCH" || git checkout "$BRANCH"

rm -rf backend/*
rsync -av --delete \
  --exclude 'build*' \
  --exclude 'dist' \
  --exclude '.venv' \
  --exclude 'venv' \
  --exclude 'node_modules' \
  --exclude '*.deb' --exclude '*.zip' --exclude '*.tar*' --exclude '*.gz' --exclude '*.7z' \
  --exclude '.toolchains' \
  --exclude '*.o' --exclude '*.so' --exclude '*.a' --exclude '*.exe' --exclude '*.out' \
  --exclude 'CMakeFiles' --exclude 'CMakeCache.txt' --exclude '*.ninja' --exclude 'compile_commands.json' \
  "$SRC"/ ./backend/

if [ ! -f backend/.gitignore ]; then
cat > backend/.gitignore <<'EOF'
/build*/
dist/
.venv/
venv/
node_modules/
*.log
*.o
*.so
*.a
*.exe
*.out
*.deb
*.zip
*.tar*
*.gz
*.7z
.toolchains/
CMakeFiles/
CMakeCache.txt
*.ninja
compile_commands.json
EOF
fi

git add backend
if git diff --cached --quiet; then
  echo "No changes to commit."
else
  git commit -m "backend: sync from RS_Gateway/backend (code-only)"
fi

git push -u origin "$BRANCH"
echo "✅ Pushed to branch: $BRANCH"
echo "👉 Создай Pull Request в GitHub из $BRANCH в main."

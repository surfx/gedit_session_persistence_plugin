# gedit Session Persistence (C)

![Session Persistence](assets/plugin.png)

Plugin nativo para o gedit 50 (Arch Linux) que restaura automaticamente sua sessão de trabalho.

## ✨ Funcionalidades
- **Restauração Completa:** Reabre arquivos do disco, documentos novos e modificações não salvas.
- **Saída Silenciosa:** Fecha o gedit instantaneamente sem perguntar "Deseja salvar?".
- **Limpeza Automática:** Remove a aba vazia inicial se houver arquivos restaurados.
- **Conflito Zero:** Resolve o problema de plugins Python quebrados no Arch Linux.

## 🧠 Como Funciona
1. **No Fechamento:** Salva a lista de arquivos e faz backup de buffers modificados em `~/.cache/gedit/session_backups/`.
2. **Na Abertura:** Compara timestamps para garantir que mudanças externas no disco não sejam sobrescritas por backups antigos.

## 📦 Instalação
```bash
cd plugins
./install.sh
```

---
*Emerson SS | Junho 2026*

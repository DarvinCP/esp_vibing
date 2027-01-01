# Passa a versão e o repositório para o código. O GitHub Actions define as duas
# variáveis; numa compilação local a versão é 0 e o OTA fica desligado.
import os

Import("env")  # noqa: F821

versao = int(os.environ.get("FW_VERSAO") or 0)
repo = os.environ.get("GITHUB_REPOSITORY", "")
env.Append(CPPDEFINES=[  # noqa: F821
    ("FW_VERSAO", versao),
    ("FW_REPO", env.StringifyMacro(repo)),  # noqa: F821
])

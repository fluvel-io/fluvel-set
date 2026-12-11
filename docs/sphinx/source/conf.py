# Configuration file for the Sphinx documentation builder.
#
# For the full list of built-in configuration values, see the documentation:
# https://www.sphinx-doc.org/en/master/usage/configuration.html

# -- Project information -----------------------------------------------------
# https://www.sphinx-doc.org/en/master/usage/configuration.html#project-information

project = 'Fluvel Set'
copyright = '2026, Fabien Bessy'
author = 'Fabien Bessy'

# The source the pages are generated from, given by scripts/generate_docs.sh
# and shown at the bottom of each page (_templates/layout.html).
import datetime
import os

_commit = os.environ.get("FLUVEL_DOCS_COMMIT", "")

html_context = {
    "fluvel_branch": os.environ.get("FLUVEL_DOCS_BRANCH", ""),
    "fluvel_commit": _commit,
    "fluvel_commit_short": _commit[:7],
    "fluvel_commit_url": f"https://github.com/fluvel-io/fluvel-set/commit/{_commit}",
    "fluvel_modified": os.environ.get("FLUVEL_DOCS_MODIFIED") == "1",
    "fluvel_built": datetime.datetime.now(datetime.timezone.utc).strftime("%d %B %Y, %H:%M UTC"),
}

html_show_sphinx = False
html_show_copyright = False


# -- General configuration ---------------------------------------------------
# https://www.sphinx-doc.org/en/master/usage/configuration.html#general-configuration

# object_description_options = [
#     ("cpp:.*", dict(include_object_type_in_xref_tooltip=False)),
# ]

source_suffix = {
    ".rst": "restructuredtext",
    ".md": "markdown",
}

extensions = [
    "breathe",
    "myst_parser",
    "sphinx_design",
]

templates_path = ['_templates']
exclude_patterns = []



# -- Options for HTML output -------------------------------------------------
# https://www.sphinx-doc.org/en/master/usage/configuration.html#options-for-html-output

html_theme = "pydata_sphinx_theme"

html_static_path = ['_static', '../../mermaid', '../../../assets/figures']

html_css_files = [
    'fluvel.css',
]

breathe_projects = {
    "Fluvel": "../../xml"
}

breathe_default_project = "Fluvel"

html_logo = "_static/fluvel.svg"

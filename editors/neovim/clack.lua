-- Neovim 0.11 or newer: put this file in ~/.config/nvim/plugin/clack.lua
vim.filetype.add({ extension = { clack = "clack", cl = "clack", rt = "clack" } })

vim.lsp.config("clack", {
  cmd = { "clack", "lsp" },
  filetypes = { "clack" },
  root_markers = { "clack.toml", ".git" },
})
vim.lsp.enable("clack")

vim.api.nvim_create_autocmd("FileType", {
  pattern = "clack",
  callback = function(a)
    vim.bo[a.buf].commentstring = "// %s"
    vim.bo[a.buf].shiftwidth, vim.bo[a.buf].expandtab = 4, true
    -- If the Rust grammar of tree-sitter is installed it colors the text before the server has answered.
    vim.treesitter.language.register("rust", "clack")
    pcall(vim.treesitter.start, a.buf, "rust")
  end,
})

vim.api.nvim_create_autocmd("LspAttach", {
  callback = function(a)
    local client = vim.lsp.get_client_by_id(a.data.client_id)
    if not client or client.name ~= "clack" then return end
    vim.lsp.completion.enable(true, client.id, a.buf, { autotrigger = true })
    vim.lsp.inlay_hint.enable(true, { bufnr = a.buf })
    vim.api.nvim_create_autocmd("BufWritePre", {
      buffer = a.buf,
      callback = function() vim.lsp.buf.format({ bufnr = a.buf, id = client.id }) end,
    })
  end,
})

-- Keep the installer brand as the default without replacing an explicit choice.
if loader.getenv("loader_brand") == nil then
    loader.setenv("loader_brand", "daemonarchy")
end

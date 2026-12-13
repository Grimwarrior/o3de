{
    "Source" : "SsdResolve.azsl",

    "DepthStencilState" : {
        "Depth" : { "Enable" : true, "CompareFunc" : "Always", "WriteMask" : "All" },
        "Stencil" : { "Enable" : false }
    },

    "ProgramSettings":
    {
      "EntryPoints":
      [
        {
          "name": "MainVS",
          "type": "Vertex"
        },
        {
          "name": "MainPS",
          "type": "Fragment"
        }
      ]
    }
}

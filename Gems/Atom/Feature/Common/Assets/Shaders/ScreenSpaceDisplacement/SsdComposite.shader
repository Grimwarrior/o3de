{
    "Source" : "SsdComposite.azsl",

    // Writes every pixel's depth: the displaced depth where something displaced lands, the copied depth elsewhere.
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

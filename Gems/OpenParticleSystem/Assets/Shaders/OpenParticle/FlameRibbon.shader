{
    "Source" : "FlameRibbon.azsl",

    "DepthStencilState" : {
        "Depth" : { "Enable" : true, "WriteMask" : "Zero", "CompareFunc" : "GreaterEqual" }
    },

    "GlobalTargetBlendState": {
        "Enable": true,
        "BlendSource": "One",
        "BlendDest": "AlphaSourceInverse",
        "BlendOp": "Add"
    },

    "RasterState": {
        "CullMode": "None"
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
    },

    "DrawList" : "transparent"
}

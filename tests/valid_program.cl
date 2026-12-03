(* Prueba integral del Front-End Paralelo de COOL
   (* Comentario anidado de nivel 2 para validar el pre-escaner de fronteras *)
*)

class Vehiculo {
    velocidad : Int <- 0;
    modelo : String <- "Generico\n\"COOL\"";

    acelerar(delta : Int) : SELF_TYPE {
        {
            velocidad <- velocidad + delta * 2;
            self;
        }
    };

    obtener_velocidad() : Int {
        velocidad
    };
};

class Automovil inherits Vehiculo {
    puertas : Int <- 4;

    evaluar() : String {
        let bonus : Int <- 10,
            total : Int <- obtener_velocidad() + bonus
        in
            if total <= 100 then
                "Velocidad normal"
            else
                "Alta velocidad"
            fi
    };
};

class Main inherits IO {
    main() : Object {
        let auto : Automovil <- (new Automovil).acelerar(30),
            i : Int <- 0
        in {
            while i < 3 loop
                {
                    out_string(auto.evaluar());
                    out_string("\n");
                    i <- i + 1;
                }
            pool;

            case auto of
                a : Automovil => out_string(a@Vehiculo.type_name());
                v : Vehiculo  => out_string(v.type_name());
            esac;
        }
    };
};
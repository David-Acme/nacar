fn main() {
    match nacar_hello::run() {
        Ok(report) => println!("{report}"),
        Err(message) => {
            eprintln!("nacar hello world failed: {message}");
            std::process::exit(1);
        }
    }
}
